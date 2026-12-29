#include "yolo_decode.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

static const float kAnchors[3][6] = {
    {10, 13, 16, 30, 33, 23},
    {30, 61, 62, 45, 59, 119},
    {116, 90, 156, 198, 373, 326},
};

const float *yolov5_default_anchors(int stride) {
	switch (stride) {
	case 8:
		return kAnchors[0];
	case 16:
		return kAnchors[1];
	case 32:
		return kAnchors[2];
	default:
		return nullptr;
	}
}

Letterbox make_letterbox(int src_w, int src_h, int dst_w, int dst_h) {
	Letterbox lb;
	lb.scale = std::min((float)dst_w / src_w, (float)dst_h / src_h);
	// RGA wants even sizes and offsets
	lb.w = std::min((int)std::lround(src_w * lb.scale) & ~1, dst_w);
	lb.h = std::min((int)std::lround(src_h * lb.scale) & ~1, dst_h);
	lb.pad_x = ((dst_w - lb.w) / 2) & ~1;
	lb.pad_y = ((dst_h - lb.h) / 2) & ~1;
	return lb;
}

void decode_head(const YoloHead &h, float conf_threshold, std::vector<Detection> &out) {
	const int step = h.channels / 3;
	const int classes = step - 5;
	const int row = h.row_stride ? h.row_stride : h.grid_w * h.channels;
	const auto f = [&h](int8_t q) { return (q - h.zp) * h.scale; };

	for (int gy = 0; gy < h.grid_h; gy++) {
		for (int gx = 0; gx < h.grid_w; gx++) {
			for (int a = 0; a < 3; a++) {
				const int8_t *p = h.data + gy * row + gx * h.channels + a * step;
				// score = objectness * class <= objectness
				const float obj = f(p[4]);
				if (obj < conf_threshold)
					continue;
				if (obj * f(*std::max_element(p + 5, p + 5 + classes)) < conf_threshold)
					continue;
				const float cx = (f(p[0]) * 2.f - 0.5f + gx) * h.stride;
				const float cy = (f(p[1]) * 2.f - 0.5f + gy) * h.stride;
				const float sw = f(p[2]) * 2.f, sh = f(p[3]) * 2.f;
				const float w = sw * sw * h.anchors[a * 2];
				const float hh = sh * sh * h.anchors[a * 2 + 1];
				for (int cls = 0; cls < classes; cls++) {
					const float score = obj * f(p[5 + cls]);
					if (score >= conf_threshold)
						out.push_back({cls, score, cx - w / 2, cy - hh / 2, cx + w / 2, cy + hh / 2});
				}
			}
		}
	}
}

static float iou(const Detection &a, const Detection &b) {
	const float w = std::min(a.x2, b.x2) - std::max(a.x1, b.x1);
	const float h = std::min(a.y2, b.y2) - std::max(a.y1, b.y1);
	if (w <= 0 || h <= 0)
		return 0;
	const float inter = w * h;
	return inter / ((a.x2 - a.x1) * (a.y2 - a.y1) + (b.x2 - b.x1) * (b.y2 - b.y1) - inter);
}

std::vector<Detection> nms(std::vector<Detection> dets, float iou_threshold, float margin,
                           size_t max_dets) {
	std::sort(dets.begin(), dets.end(),
	          [](const Detection &a, const Detection &b) { return a.score > b.score; });
	std::vector<Detection> best;
	std::vector<bool> unsure;
	for (const auto &d : dets) {
		size_t i = 0;
		while (i < best.size() && iou(best[i], d) <= iou_threshold)
			i++;
		if (i == best.size()) {
			best.push_back(d);
			unsure.push_back(false);
		} else if (best[i].cls != d.cls && best[i].score - d.score < margin) {
			unsure[i] = true;
		}
	}
	std::vector<Detection> keep;
	for (size_t i = 0; i < best.size() && keep.size() < max_dets; i++)
		if (!unsure[i])
			keep.push_back(best[i]);
	return keep;
}

void drop_small(std::vector<Detection> &dets, float min_size) {
	dets.erase(std::remove_if(dets.begin(), dets.end(),
	                          [min_size](const Detection &d) {
		                          return std::max(d.x2 - d.x1, d.y2 - d.y1) < min_size;
	                          }),
	           dets.end());
}

void drop_weak(std::vector<Detection> &dets, const std::vector<float> &min_scores) {
	dets.erase(std::remove_if(dets.begin(), dets.end(),
	                          [&min_scores](const Detection &d) {
		                          return min_scores[d.cls] >= 1 || d.score < min_scores[d.cls];
	                          }),
	           dets.end());
}

void map_to_frame(std::vector<Detection> &dets, const Letterbox &lb, int src_w, int src_h) {
	const auto clamp = [](float v, float hi) { return std::max(0.f, std::min(v, hi)); };
	for (auto &d : dets) {
		d.x1 = clamp((d.x1 - lb.pad_x) / lb.scale, src_w);
		d.x2 = clamp((d.x2 - lb.pad_x) / lb.scale, src_w);
		d.y1 = clamp((d.y1 - lb.pad_y) / lb.scale, src_h);
		d.y2 = clamp((d.y2 - lb.pad_y) / lb.scale, src_h);
	}
}

static uint32_t last_frames(int n) { return n >= 32 ? ~0u : (1u << n) - 1; }

SignFilter::SignFilter(int classes, int window, int need, int gap)
    : window_mask_(last_frames(window)), gap_mask_(last_frames(gap)), need_(need),
      history_(classes, 0), active_(classes, false) {}

std::vector<Detection> SignFilter::update(const std::vector<Detection> &dets) {
	std::vector<Detection> fresh;
	for (size_t c = 0; c < history_.size(); c++) {
		const Detection *best = nullptr;
		for (const auto &d : dets)
			if (d.cls == (int)c && (!best || d.score > best->score))
				best = &d;
		history_[c] = ((history_[c] << 1) | (best ? 1 : 0)) & gap_mask_;
		if (!history_[c])
			active_[c] = false;
		if (best && !active_[c] && __builtin_popcount(history_[c] & window_mask_) >= need_) {
			active_[c] = true;
			fresh.push_back(*best);
		}
	}
	return fresh;
}

bool load_labels(const char *path, std::vector<std::string> &labels,
                 std::vector<float> &min_scores) {
	labels.clear();
	min_scores.clear();
	std::ifstream in(path);
	if (!in) {
		fprintf(stderr, "cannot open %s\n", path);
		return false;
	}
	int number = 0;
	for (std::string line; std::getline(in, line);) {
		number++;
		while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
			line.pop_back();
		if (line.empty())
			continue;
		float min_score = 0;
		const size_t tab = line.find('\t');
		if (tab != std::string::npos) {
			char *end;
			min_score = strtof(line.c_str() + tab + 1, &end);
			if (end == line.c_str() + tab + 1 || *end || !(min_score >= 0 && min_score <= 1)) {
				fprintf(stderr, "%s:%d: the minimum score after the tab must be from 0 to 1\n", path,
				        number);
				return false;
			}
			line.resize(tab);
		}
		labels.push_back(line);
		min_scores.push_back(min_score);
	}
	return true;
}
