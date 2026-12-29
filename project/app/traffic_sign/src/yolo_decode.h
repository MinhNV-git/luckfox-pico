// YOLOv5 int8 head decoding, letterbox geometry and temporal filtering.
// No Rockchip dependency, so it can be tested on the host.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Detection {
	int cls;
	float score;
	float x1, y1, x2, y2; // model input pixels until map_to_frame()
};

// One output tensor, int8 affine, NHWC with 3 * (5 + classes) channels.
struct YoloHead {
	const int8_t *data;
	int grid_h, grid_w, channels;
	int row_stride; // elements per grid row, 0 means grid_w * channels
	int zp;
	float scale;
	int stride;           // input size / grid size: 8, 16 or 32
	const float *anchors; // 3 pairs of w,h in input pixels
};

struct Letterbox {
	float scale;
	int pad_x, pad_y; // offset of the image inside the model input
	int w, h;         // image size inside the model input
};

// Anchors for stride 8, 16 or 32, nullptr otherwise.
const float *yolov5_default_anchors(int stride);

Letterbox make_letterbox(int src_w, int src_h, int dst_w, int dst_h);

// Appends one box per class over the threshold, so nms() also sees the runner-up
// classes of a cell. The export must include the sigmoid.
void decode_head(const YoloHead &head, float conf_threshold, std::vector<Detection> &out);

// Non-maximum suppression over all classes, best score first: one place in the
// picture holds one sign. A sign whose runner-up class scores within `margin`
// is dropped, because a wrong sign is worse than a missed one.
std::vector<Detection> nms(std::vector<Detection> dets, float iou_threshold, float margin,
                           size_t max_dets);

// Drops boxes whose longer side is under `min_size` model pixels. The model still
// finds signs that small, but mixes up those that look alike.
void drop_small(std::vector<Detection> &dets, float min_size);

// Drops boxes that score below the minimum of their class, for classes the model
// tends to see where there are none. A minimum of 1 drops them all: such a class only
// keeps other signs from being taken for a wanted one.
void drop_weak(std::vector<Detection> &dets, const std::vector<float> &min_scores);

void map_to_frame(std::vector<Detection> &dets, const Letterbox &lb, int src_w, int src_h);

// Reports a sign once it was seen in `need` of the last `window` frames, and
// again only after it has been absent for `gap` frames (window <= gap <= 32).
class SignFilter {
public:
	SignFilter(int classes, int window, int need, int gap);
	std::vector<Detection> update(const std::vector<Detection> &dets);

private:
	uint32_t window_mask_, gap_mask_;
	int need_;
	std::vector<uint32_t> history_;
	std::vector<bool> active_;
};

// One name per line. A tab and a number after the name set the minimum score of
// that class (0 if absent, 1 to never report it). Says on stderr what is wrong when it
// returns false.
bool load_labels(const char *path, std::vector<std::string> &labels,
                 std::vector<float> &min_scores);
