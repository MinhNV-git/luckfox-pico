// Traffic sign detection on RV1103: camera (VI) -> RGA letterbox -> NPU ->
// YOLOv5 decoding. Replaces rkipc: both need the camera and its memory.
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <getopt.h>
#include <memory>
#include <time.h>
#include <unistd.h>

#include <rk_aiq_user_api2_ae.h>
#include <rk_aiq_user_api2_sysctl.h>

#include "im2d.hpp"
#include "rk_mpi_mb.h"
#include "rk_mpi_sys.h"
#include "rk_mpi_vi.h"
#include "rknn_api.h"

#include "yolo_decode.h"

static volatile sig_atomic_t g_quit = 0;
static void on_signal(int) { g_quit = 1; }

static double now_ms() {
	timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

class Camera {
public:
	bool open(int w, int h, const char *iq_dir) {
		rk_aiq_static_info_t info;
		memset(&info, 0, sizeof(info));
		setenv("HDR_MODE", "0", 1);
		if (rk_aiq_uapi2_sysctl_enumStaticMetas(0, &info)) {
			fprintf(stderr, "camera: no sensor found\n");
			return false;
		}
		aiq_ = rk_aiq_uapi2_sysctl_init(info.sensor_info.sensor_name, iq_dir, nullptr, nullptr);
		if (!aiq_ || rk_aiq_uapi2_sysctl_prepare(aiq_, 0, 0, RK_AIQ_WORKING_MODE_NORMAL) ||
		    rk_aiq_uapi2_sysctl_start(aiq_)) {
			fprintf(stderr, "camera: image tuning failed for %s in %s\n",
			        info.sensor_info.sensor_name, iq_dir);
			return false;
		}
		aiq_started_ = true;
		// With the MIS5001 tuning file, auto exposure stays at its start value
		// (black picture indoors) until a fixed frame rate is set. 25 as in rkipc.
		Uapi_ExpSwAttrV2_t exp;
		memset(&exp, 0, sizeof(exp));
		if (rk_aiq_user_api2_ae_getExpSwAttr(aiq_, &exp)) {
			fprintf(stderr, "camera: cannot read exposure settings\n");
			return false;
		}
		exp.stAuto.stFrmRate.isFpsFix = true;
		exp.stAuto.stFrmRate.FpsValue = 25;
		if (rk_aiq_user_api2_ae_setExpSwAttr(aiq_, exp)) {
			fprintf(stderr, "camera: cannot set exposure settings\n");
			return false;
		}

		if (RK_MPI_SYS_Init()) {
			fprintf(stderr, "camera: RK_MPI_SYS_Init failed\n");
			return false;
		}
		sys_ = true;
		VI_DEV_ATTR_S dev;
		memset(&dev, 0, sizeof(dev));
		if (RK_MPI_VI_GetDevAttr(0, &dev) == RK_ERR_VI_NOT_CONFIG)
			RK_MPI_VI_SetDevAttr(0, &dev);
		if (RK_MPI_VI_GetDevIsEnable(0) != RK_SUCCESS) {
			VI_DEV_BIND_PIPE_S bind;
			memset(&bind, 0, sizeof(bind));
			bind.u32Num = 1;
			bind.PipeId[0] = 0;
			if (RK_MPI_VI_EnableDev(0) || RK_MPI_VI_SetDevBindPipe(0, &bind)) {
				fprintf(stderr, "camera: cannot enable VI device\n");
				return false;
			}
		}
		VI_CHN_ATTR_S chn;
		memset(&chn, 0, sizeof(chn));
		chn.stIspOpt.u32BufCount = 2;
		chn.stIspOpt.enMemoryType = VI_V4L2_MEMORY_TYPE_DMABUF;
		chn.stSize.u32Width = w;
		chn.stSize.u32Height = h;
		chn.enPixelFormat = RK_FMT_YUV420SP;
		chn.enCompressMode = COMPRESS_MODE_NONE;
		chn.u32Depth = 1;
		if (RK_MPI_VI_SetChnAttr(0, 0, &chn) || RK_MPI_VI_EnableChn(0, 0)) {
			fprintf(stderr, "camera: cannot enable %dx%d channel\n", w, h);
			return false;
		}
		chn_ = true;
		return true;
	}
	bool get(VIDEO_FRAME_INFO_S *f) { return RK_MPI_VI_GetChnFrame(0, 0, f, 1000) == RK_SUCCESS; }
	void release(VIDEO_FRAME_INFO_S *f) { RK_MPI_VI_ReleaseChnFrame(0, 0, f); }
	~Camera() {
		if (chn_)
			RK_MPI_VI_DisableChn(0, 0);
		if (sys_) {
			RK_MPI_VI_DisableDev(0);
			RK_MPI_SYS_Exit();
		}
		if (aiq_started_)
			rk_aiq_uapi2_sysctl_stop(aiq_, false);
		if (aiq_)
			rk_aiq_uapi2_sysctl_deinit(aiq_);
	}

private:
	rk_aiq_sys_ctx_t *aiq_ = nullptr;
	bool aiq_started_ = false, sys_ = false, chn_ = false;
};

class Model {
public:
	int w = 0, h = 0, w_stride = 0, classes = 0;
	rknn_tensor_mem *in = nullptr;

	bool load(const char *path, bool bench) {
		int r = rknn_init(&ctx_, (void *)path, 0, 0, nullptr);
		if (r) {
			ctx_ = 0;
			fprintf(stderr, "model: rknn_init(%s) failed: %d\n", path, r);
			return false;
		}
		rknn_input_output_num n;
		rknn_query(ctx_, RKNN_QUERY_IN_OUT_NUM, &n, sizeof(n));
		rknn_tensor_attr a;
		memset(&a, 0, sizeof(a));
		rknn_query(ctx_, RKNN_QUERY_NATIVE_INPUT_ATTR, &a, sizeof(a));
		if (n.n_input != 1 || a.n_dims != 4 || a.dims[3] != 3) {
			fprintf(stderr, "model: need a single NHWC RGB input\n");
			return false;
		}
		h = a.dims[1];
		w = a.dims[2];
		w_stride = a.w_stride ? a.w_stride : w;
		// 0..255 RGB; mean/std must be built into the model at conversion
		a.type = RKNN_TENSOR_UINT8;
		a.fmt = RKNN_TENSOR_NHWC;
		in = rknn_create_mem(ctx_, a.size_with_stride);
		if (!in || rknn_set_io_mem(ctx_, in, &a)) {
			fprintf(stderr, "model: cannot allocate input\n");
			return false;
		}
		for (uint32_t i = 0; i < n.n_output; i++) {
			memset(&a, 0, sizeof(a));
			a.index = i;
			rknn_query(ctx_, RKNN_QUERY_NATIVE_NHWC_OUTPUT_ATTR, &a, sizeof(a));
			rknn_tensor_mem *m = rknn_create_mem(ctx_, a.size_with_stride);
			if (!m)
				return false;
			out_.push_back(m);
			if (rknn_set_io_mem(ctx_, m, &a)) {
				fprintf(stderr, "model: cannot allocate output %u\n", i);
				return false;
			}
			if (!bench && !add_head(a, m))
				return false;
		}
		rknn_mem_size s;
		if (!rknn_query(ctx_, RKNN_QUERY_MEM_SIZE, &s, sizeof(s)))
			printf("model: %dx%d, %d classes, weights %u KB, internal %u KB\n", w, h, classes,
			       s.total_weight_size / 1024, s.total_internal_size / 1024);
		return true;
	}
	bool run() { return rknn_run(ctx_, nullptr) == 0; }
	std::vector<Detection> detect(float conf, float iou) {
		const float margin = 0.1f;
		std::vector<Detection> d;
		// also decode runner-ups just below the threshold, for the margin check
		for (const auto &hd : heads_)
			decode_head(hd, std::max(conf - margin, 0.05f), d);
		d = nms(std::move(d), iou, margin, 20);
		d.erase(std::remove_if(d.begin(), d.end(),
		                       [conf](const Detection &x) { return x.score < conf; }),
		        d.end());
		return d;
	}
	~Model() {
		if (in)
			rknn_destroy_mem(ctx_, in);
		for (auto m : out_)
			rknn_destroy_mem(ctx_, m);
		if (ctx_)
			rknn_destroy(ctx_);
	}

private:
	bool add_head(const rknn_tensor_attr &a, rknn_tensor_mem *m) {
		const int ch = a.n_dims == 4 ? a.dims[3] : 0;
		const int stride = a.n_dims == 4 && a.dims[2] ? w / a.dims[2] : 0;
		const float *anchors = yolov5_default_anchors(stride);
		if (!anchors || ch % 3 || ch / 3 <= 5 || a.type != RKNN_TENSOR_INT8 ||
		    (classes && classes != ch / 3 - 5)) {
			fprintf(stderr, "model: output %u is not an int8 YOLOv5 head\n", a.index);
			return false;
		}
		classes = ch / 3 - 5;
		heads_.push_back({(const int8_t *)m->virt_addr, (int)a.dims[1], (int)a.dims[2], ch,
		                  (int)(a.w_stride ? a.w_stride : a.dims[2]) * ch, a.zp, a.scale, stride,
		                  anchors});
		return true;
	}
	rknn_context ctx_ = 0;
	std::vector<rknn_tensor_mem *> out_;
	std::vector<YoloHead> heads_;
};

// A part of the upright camera picture.
struct View {
	int x, y, w, h;
};

// Colour conversion, crop, resize, optional 180 degree turn, into the padded input.
static bool preprocess(const VIDEO_FRAME_S &f, const Model &m, const View &v,
                       const Letterbox &lb, bool rot180) {
	const int src_size = f.u32VirWidth * f.u32VirHeight * 3 / 2;
	rga_buffer_handle_t sh = importbuffer_fd(RK_MPI_MB_Handle2Fd(f.pMbBlk), src_size);
	rga_buffer_handle_t dh = importbuffer_fd(m.in->fd, m.in->size);
	IM_STATUS st = IM_STATUS_FAILED;
	if (sh && dh) {
		rga_buffer_t src = wrapbuffer_handle(sh, f.u32Width, f.u32Height, RK_FORMAT_YCbCr_420_SP,
		                                     f.u32VirWidth, f.u32VirHeight);
		rga_buffer_t dst =
		    wrapbuffer_handle(dh, m.w, m.h, RK_FORMAT_RGB_888, m.w_stride, m.h);
		rga_buffer_t pat;
		memset(&pat, 0, sizeof(pat));
		// the turn happens after the crop, so look for the view in the turned frame
		im_rect sr = {rot180 ? (int)f.u32Width - v.x - v.w : v.x,
		              rot180 ? (int)f.u32Height - v.y - v.h : v.y, v.w, v.h};
		im_rect dr = {lb.pad_x, lb.pad_y, lb.w, lb.h}, pr = {0, 0, 0, 0};
		st = improcess(src, dst, pat, sr, dr, pr, IM_SYNC | (rot180 ? IM_HAL_TRANSFORM_ROT_180 : 0));
		if (st != IM_STATUS_SUCCESS)
			fprintf(stderr, "rga: %s\n", imStrError(st));
	}
	if (sh)
		releasebuffer_handle(sh);
	if (dh)
		releasebuffer_handle(dh);
	return st == IM_STATUS_SUCCESS;
}

static void save_input(const char *path, const Model &m) {
	FILE *fp = fopen(path, "wb");
	if (!fp) {
		perror(path);
		return;
	}
	fprintf(fp, "P6\n%d %d\n255\n", m.w, m.h);
	for (int y = 0; y < m.h; y++)
		fwrite((char *)m.in->virt_addr + y * m.w_stride * 3, 3, m.w, fp);
	fclose(fp);
}

// Loads a P6 picture that already has the size of the model input.
static bool load_input(const char *path, Model &m) {
	FILE *fp = fopen(path, "rb");
	if (!fp) {
		perror(path);
		return false;
	}
	int w = 0, h = 0, max = 0;
	bool ok = fscanf(fp, "P6 %d %d %d", &w, &h, &max) == 3 && fgetc(fp) != EOF && w == m.w &&
	          h == m.h && max == 255;
	for (int y = 0; ok && y < h; y++)
		ok = fread((char *)m.in->virt_addr + y * m.w_stride * 3, 3, w, fp) == (size_t)w;
	fclose(fp);
	if (!ok)
		fprintf(stderr, "%s: need a complete %dx%d P6 picture\n", path, m.w, m.h);
	return ok;
}

// Runs the model on pictures instead of the camera, boxes in model pixels.
static int run_files(Model &m, const std::vector<std::string> &labels,
                     const std::vector<float> &min_scores, float conf, int min_size, char **files,
                     int count) {
	for (int i = 0; i < count; i++) {
		if (!load_input(files[i], m))
			return 1;
		if (!m.run()) {
			fprintf(stderr, "inference failed\n");
			return 1;
		}
		printf("file %s\n", files[i]);
		auto dets = m.detect(conf, 0.45f);
		drop_small(dets, min_size);
		drop_weak(dets, min_scores);
		for (const auto &d : dets)
			printf("det %s score=%.2f box=%d,%d,%d,%d\n", labels[d.cls].c_str(), d.score,
			       (int)d.x1, (int)d.y1, (int)d.x2, (int)d.y2);
	}
	return 0;
}

static void usage(const char *name) {
	fprintf(stderr,
	        "usage: %s [options] [picture.ppm ...]\n"
	        "  With pictures of the model input size, they are used instead of the camera.\n"
	        "  -m FILE  model (default /oem/usr/share/traffic_sign/signs.rknn)\n"
	        "  -l FILE  one label per line, with a tab and a minimum score for classes that\n"
	        "           need more than -c (default labels.txt next to the default model)\n"
	        "  -a DIR   camera tuning files (default /oem/usr/share/iqfiles)\n"
	        "  -s WxH   camera frame size (default 1440x1080)\n"
	        "  -z N,X,Y look only at the part from X,Y on that is N times smaller than the frame,\n"
	        "           to read signs from further away; N = 1 is the whole frame. Up to 4 times,\n"
	        "           the frames take turns (default: four parts with N = 3, side by side, for the\n"
	        "           whole width around the horizon). -z off is the same as -z 1,0,0\n"
	        "  -p N     ignore signs smaller than N pixels in the model input (default 28, 0 for all)\n"
	        "  -c CONF  score threshold (default 0.4)\n"
	        "  -r       turn the picture by 180 degrees\n"
	        "  -n N     stop after N frames\n"
	        "  -d FILE  save the last model input as a PPM picture; which -z part it shows depends on\n"
	        "           the number of frames\n"
	        "  -v       print every detection of every frame, for tuning\n"
	        "  -b       benchmark: accept any RGB model, do not decode\n",
	        name);
}

int main(int argc, char **argv) {
	int end = 0; // where sscanf stopped, to refuse trailing characters
	const char *model_path = "/oem/usr/share/traffic_sign/signs.rknn";
	const char *label_path = "/oem/usr/share/traffic_sign/labels.txt", *dump = nullptr;
	const char *iq_dir = "/oem/usr/share/iqfiles";
	int cam_w = 1440, cam_h = 1080, max_frames = 0, min_size = 28;
	struct Zoom {
		int n, x, y; // 1/n of the width and height, from x,y on
	};
	std::vector<Zoom> zooms;
	float conf = 0.4f;
	bool rot180 = false, bench = false, verbose = false;
	for (int c; (c = getopt(argc, argv, "m:l:a:s:z:p:c:n:d:rbv")) != -1;) {
		switch (c) {
		case 'm': model_path = optarg; break;
		case 'l': label_path = optarg; break;
		case 'a': iq_dir = optarg; break;
		case 's':
			if (sscanf(optarg, "%dx%d", &cam_w, &cam_h) != 2 || cam_w <= 0 || cam_h <= 0 ||
			    cam_w % 2 || cam_h % 2) {
				fprintf(stderr, "-s needs a positive, even WxH\n");
				usage(argv[0]);
				return 2;
			}
			break;
		case 'z': {
			Zoom z = {1, 0, 0};
			if (strcmp(optarg, "off") &&
			    (sscanf(optarg, "%d,%d,%d%n", &z.n, &z.x, &z.y, &end) != 3 || optarg[end] ||
			     z.n < 1 || z.n > 8 || z.x < 0 || z.y < 0 || z.x % 2 || z.y % 2)) {
				fprintf(stderr, "-z needs N,X,Y with N from 1 to 8 and even X,Y, or off\n");
				usage(argv[0]);
				return 2;
			}
			zooms.push_back(z);
			break;
		}
		case 'p':
			if (sscanf(optarg, "%d%n", &min_size, &end) != 1 || optarg[end] || min_size < 0) {
				fprintf(stderr, "-p needs a number of pixels, 0 for no limit\n");
				usage(argv[0]);
				return 2;
			}
			break;
		case 'c':
			conf = atof(optarg);
			if (!(conf > 0 && conf <= 1)) {
				fprintf(stderr, "-c needs a number over 0 and up to 1\n");
				usage(argv[0]);
				return 2;
			}
			break;
		case 'n': max_frames = atoi(optarg); break;
		case 'd': dump = optarg; break;
		case 'r': rot180 = true; break;
		case 'b': bench = true; break;
		case 'v': verbose = true; break;
		default: usage(argv[0]); return 2;
		}
	}
	if (zooms.empty()) // the whole width around the horizon; each part overlaps the next one, and
	                   // the order leaves a frame between most neighbours
		zooms = {{3, 0, cam_h / 8 * 2},
		         {3, cam_w * 17 / 72 * 2, cam_h / 8 * 2},
		         {3, cam_w * 7 / 72 * 2, cam_h / 8 * 2},
		         {3, cam_w / 3 * 2, cam_h / 8 * 2}};
	std::vector<View> views;
	for (const Zoom &z : zooms) {
		const View v = {z.x, z.y, cam_w / z.n / 2 * 2, cam_h / z.n / 2 * 2};
		if (v.x > cam_w - v.w || v.y > cam_h - v.h) {
			fprintf(stderr, "-z %d,X,Y must be within %d,%d\n", z.n, cam_w - v.w, cam_h - v.h);
			return 2;
		}
		views.push_back(v);
	}
	const int n_views = views.size();
	if (n_views > 4) {
		fprintf(stderr, "-z can be given up to 4 times\n");
		return 2;
	}
	setlinebuf(stdout);
	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	// model first: its memory need is fixed, so a lack of it shows up early
	Model model;
	if (!model.load(model_path, bench))
		return 1;
	std::vector<std::string> labels;
	std::vector<float> min_scores;
	if (!bench) {
		if (!load_labels(label_path, labels, min_scores))
			return 1;
		if ((int)labels.size() != model.classes) {
			fprintf(stderr, "labels: %zu names for %d classes\n", labels.size(), model.classes);
			return 1;
		}
	}
	if (optind < argc && !bench)
		return run_files(model, labels, min_scores, conf, min_size, argv + optind, argc - optind);

	Camera cam;
	if (!cam.open(cam_w, cam_h, iq_dir))
		return 1;

	// All views have the shape of the frame, so the bars stay untouched.
	const Letterbox lb = make_letterbox(cam_w, cam_h, model.w, model.h);
	memset(model.in->virt_addr, 114, model.in->size);
	// A distant sign shows up in one view only, so it is gone after 5 frames of that view.
	// The window holds just enough frames to see it 3 times in one view: more frames to
	// collect 3 hits also let more misreadings through.
	SignFilter filter(model.classes, std::max(5, 2 * n_views + 1), 3, 5 * n_views);
	double t_rga = 0, t_npu = 0, t_post = 0, t_start = now_ms(), t_report = t_start;
	int frames = 0, total = 0, misses = 0;
	int rc = 0;
	while (!g_quit && (!max_frames || total < max_frames)) {
		VIDEO_FRAME_INFO_S f;
		memset(&f, 0, sizeof(f));
		if (!cam.get(&f)) {
			if (++misses >= 5) {
				fprintf(stderr, "camera: no frame for %d s\n", misses);
				rc = 1;
				break;
			}
			continue;
		}
		misses = 0;
		const double t0 = now_ms();
		const View &view = views[total % n_views];
		const bool ok = preprocess(f.stVFrame, model, view, lb, rot180);
		cam.release(&f);
		const double t1 = now_ms();
		if (!ok || !model.run()) {
			fprintf(stderr, "inference failed\n");
			rc = 1;
			break;
		}
		const double t2 = now_ms();
		if (!bench) {
			auto dets = model.detect(conf, 0.45f);
			drop_small(dets, min_size);
			Letterbox vlb = lb;
			vlb.scale = (float)lb.w / view.w;
			map_to_frame(dets, vlb, view.w, view.h);
			for (auto &d : dets) {
				d.x1 += view.x, d.x2 += view.x;
				d.y1 += view.y, d.y2 += view.y;
			}
			for (const auto &d : dets)
				if (verbose)
					printf("raw %d %s score=%.2f box=%d,%d,%d,%d view=%d\n", total,
					       labels[d.cls].c_str(), d.score, (int)d.x1, (int)d.y1, (int)d.x2,
					       (int)d.y2, total % n_views + 1);
			// After the -v output, which helps to choose the scores. Also after nms(), so a weak
			// box still hides others in its place: dropping it before gained no right sign on
			// 1866 test pictures and one wrong one.
			drop_weak(dets, min_scores);
			for (const auto &d : filter.update(dets))
				printf("sign %s score=%.2f box=%d,%d,%d,%d\n", labels[d.cls].c_str(), d.score,
				       (int)d.x1, (int)d.y1, (int)d.x2, (int)d.y2);
		}
		const double t3 = now_ms();
		t_rga += t1 - t0;
		t_npu += t2 - t1;
		t_post += t3 - t2;
		frames++;
		total++;
		if (t3 - t_report >= 10000 || total == max_frames) {
			printf("stats fps=%.1f rga=%.1fms npu=%.1fms post=%.1fms\n",
			       frames * 1e3 / (t3 - t_report), t_rga / frames, t_npu / frames, t_post / frames);
			t_rga = t_npu = t_post = 0;
			frames = 0;
			t_report = t3;
		}
	}
	if (dump && total)
		save_input(dump, model);
	printf("done frames=%d\n", total);
	return rc;
}
