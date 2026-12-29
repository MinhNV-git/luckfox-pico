// Host test: make -C project/app/traffic_sign test
#include "../src/yolo_decode.h"

#include <cmath>
#include <cstdio>

static int failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); \
			failed++; \
		} \
	} while (0)
static bool near(float a, float b, float e) { return std::fabs(a - b) <= e; }

int main() {
	// 640x480 into 320x320: 320x240 with 40 px bars
	Letterbox lb = make_letterbox(640, 480, 320, 320);
	CHECK(lb.w == 320 && lb.h == 240 && lb.pad_x == 0 && lb.pad_y == 40);

	// 2 classes, padded rows, one box in cell (4,3), anchor 1, stride 16
	const int ch = 3 * 7, g = 20, row = g * ch + 12;
	std::vector<int8_t> t(row * g, -128);
	const float scale = 1 / 256.f;
	const auto q = [&](float v) { return (int8_t)std::lround(v / scale - 128); };
	int8_t *p = &t[3 * row + 4 * ch + 7];
	p[0] = p[1] = q(0.5f); // centre of the cell
	p[2] = p[3] = q(0.5f); // exactly the anchor size
	p[4] = q(0.9f);
	p[5] = q(0.1f);
	p[6] = q(0.8f);
	YoloHead h{t.data(), g, g, ch, row, -128, scale, 16, yolov5_default_anchors(16)};
	std::vector<Detection> d;
	decode_head(h, 0.4f, d);
	CHECK(d.size() == 1);
	CHECK(d[0].cls == 1 && near(d[0].score, 0.72f, 0.01f));
	CHECK(near((d[0].x1 + d[0].x2) / 2, 72, 0.5f) && near((d[0].y1 + d[0].y2) / 2, 56, 0.5f));
	CHECK(near(d[0].x2 - d[0].x1, 62, 0.5f) && near(d[0].y2 - d[0].y1, 45, 0.5f));
	// both classes of the cell are decoded, and a close runner-up makes it unsure
	std::vector<Detection> two;
	decode_head(h, 0.05f, two);
	CHECK(two.size() == 2 && nms(two, 0.45f, 0.1f, 10).size() == 1);
	p[5] = q(0.79f);
	two.clear();
	decode_head(h, 0.4f, two);
	CHECK(two.size() == 2 && nms(two, 0.45f, 0.1f, 10).empty());
	map_to_frame(d, lb, 640, 480);
	CHECK(near((d[0].x1 + d[0].x2) / 2, 144, 1) && d[0].y1 == 0 && near(d[0].y2, 77, 1)); // top is clipped

	// too small to tell look-alikes apart: the longer side counts
	std::vector<Detection> sizes{{0, .9f, 0, 0, 27, 20}, {1, .9f, 0, 0, 10, 28}};
	drop_small(sizes, 28);
	CHECK(sizes.size() == 1 && sizes[0].cls == 1);
	drop_small(sizes, 0);
	CHECK(sizes.size() == 1);

	// only the class with a minimum score of its own is held to it
	std::vector<Detection> weak{{0, .5f, 0, 0, 1, 1}, {1, .79f, 0, 0, 1, 1}, {1, .8f, 0, 0, 1, 1}};
	drop_weak(weak, {0, .8f});
	CHECK(weak.size() == 2 && weak[0].cls == 0 && near(weak[1].score, .8f, 1e-6f));

	// a minimum of 1 means never, also for a perfect score
	std::vector<Detection> other{{0, 1.f, 0, 0, 1, 1}, {1, 1.f, 0, 0, 1, 1}};
	drop_weak(other, {0, 1});
	CHECK(other.size() == 1 && other[0].cls == 0);

	const char *path = "out/test_labels.txt";
	std::vector<std::string> names;
	std::vector<float> mins;
	const auto labels_from = [&](const char *text) {
		FILE *file = fopen(path, "w");
		fputs(text, file);
		fclose(file);
		return load_labels(path, names, mins);
	};
	CHECK(labels_from("A one\r\n\nB two\t0.8\r\nC\n"));
	CHECK(names.size() == 3 && names[0] == "A one" && names[1] == "B two" && names[2] == "C");
	CHECK(mins.size() == 3 && mins[0] == 0 && near(mins[1], .8f, 1e-6f) && mins[2] == 0);
	CHECK(!labels_from("A\t80\n") && !labels_from("A\tx\n"));
	CHECK(!labels_from("A\t\n") && !labels_from("A\t0.8 x\n"));
	remove(path);
	CHECK(!load_labels(path, names, mins));

	// overlaps suppressed across classes, distant box kept
	auto n = nms({{0, .6f, 0, 0, 10, 10}, {0, .9f, 1, 1, 11, 11}, {1, .5f, 0, 0, 10, 10}, {0, .4f, 50, 50, 60, 60}},
	             0.45f, 0.1f, 10);
	CHECK(n.size() == 2 && n[0].cls == 0 && near(n[0].score, .9f, 1e-6f) && near(n[1].score, .4f, 1e-6f));
	// two classes about equally likely in one place: neither is reported
	n = nms({{0, .50f, 0, 0, 10, 10}, {1, .43f, 0, 0, 10, 10}, {2, .4f, 50, 50, 60, 60}}, 0.45f, 0.1f, 10);
	CHECK(n.size() == 1 && n[0].cls == 2);
	// close scores of the same class are not a conflict
	n = nms({{0, .50f, 0, 0, 10, 10}, {0, .49f, 0, 0, 10, 10}}, 0.45f, 0.1f, 10);
	CHECK(n.size() == 1);

	// announced once after 3 of 5 frames, again only after a full gap
	SignFilter f(2, 5, 3, 5);
	const std::vector<Detection> seen{{1, .8f, 0, 0, 1, 1}}, none;
	CHECK(f.update(seen).empty());
	CHECK(f.update(none).empty());
	CHECK(f.update(seen).empty());
	CHECK(f.update(seen).size() == 1);
	CHECK(f.update(seen).empty());
	for (int i = 0; i < 5; i++)
		f.update(none);
	f.update(seen);
	f.update(seen);
	CHECK(f.update(seen).size() == 1);

	// seen in every second frame only: a few misses in a row do not announce it again
	SignFilter z(2, 5, 3, 10);
	int said = 0;
	for (int i = 0; i < 24; i++)
		said += z.update(i % 2 == 0 && !(i > 6 && i < 14) ? seen : none).size();
	CHECK(said == 1);
	for (int i = 0; i < 10; i++)
		z.update(none);
	for (int i = 0; i < 5; i++)
		said += z.update(i % 2 == 0 ? seen : none).size();
	CHECK(said == 2);

	puts(failed ? "FAILED" : "OK");
	return failed != 0;
}
