# Train model nhận diện biển báo Việt Nam

Hướng dẫn train lại model YOLOv5n cho app `traffic_sign` trên Luckfox Pico Plus (RV1103). Việc train chạy trên Google Colab, không cần GPU trên máy.

Muốn hiểu code lấy từ đâu, từng phần làm gì, đầu ra được xử lý thế nào và cách train lần tiếp theo, xem [CHI_TIET_TRAIN.md](CHI_TIET_TRAIN.md).

## Trong thư mục này

| File | Nội dung |
|---|---|
| `CHI_TIET_TRAIN.md` | Giải thích chi tiết code, đầu ra và cách train tiếp |
| `traffic_sign_colab.ipynb` | Toàn bộ code train: tải dữ liệu, tạo thêm ảnh, train, đo, chuyển sang file cho board |
| `last_training/best.pt` | Model v2 đang dùng trong app (train ngày 28/12/2026), dùng để xuất lại hoặc làm điểm bắt đầu cho lần train sau, xem mục "Dùng lại `best.pt`" |
| `last_training/results.csv`, `results.png` | Số liệu và biểu đồ của 100 vòng train |
| `last_training/confusion_matrix.png` | Model nhầm loại biển nào với loại nào |

> **Notebook đang là bản v3b. App vẫn dùng model v2.** Bản v3a (train ngày 30/12/2026) và bản v3b (train ngày 31/12/2026) đều không tốt hơn v2 khi thử bằng video, nên không đưa vào app. `last_training/`, file model trong app và mục "Kết quả của model v2 đang dùng" vẫn là của bản v2. Xem [Kết quả của bản v3a](CHI_TIET_TRAIN.md#kết-quả-của-bản-v3a), [Kết quả của bản v3b](CHI_TIET_TRAIN.md#kết-quả-của-bản-v3b) và [Bản v3b khác bản v3a thế nào](CHI_TIET_TRAIN.md#bản-v3b-khác-bản-v3a-thế-nào).

Hai file app đang dùng, cũng từ lần train này, nằm trong thư mục của app:
[signs_416.rknn](../project/app/traffic_sign/model/signs_416.rknn) và [labels.txt](../project/app/traffic_sign/model/labels.txt).

Ảnh, file `.onnx` và các công cụ không lưu ở đây. Notebook tự tải hoặc tự tạo lại, nguồn ghi ở cuối trang.

## Dữ liệu lấy ở đâu

Bộ ảnh: [Vietnam-Traffic-Sign-Detection, phiên bản 6](https://universe.roboflow.com/vietnam-traffic-sign-detection/vietnam-traffic-sign-detection-2i2j8/dataset/6) trên Roboflow. Bộ này có 3.680 ảnh đường phố, 59 loại biển theo mã QCVN 41. Trang của bộ ảnh ghi giấy phép Public Domain.

Có hai cách lấy, chọn một:

**Cách 1: để notebook tự tải.**
1. Đăng nhập [Roboflow](https://app.roboflow.com), vào **Settings → API Keys**, chép **Private API Key** ([hướng dẫn](https://docs.roboflow.com/developer/authentication/find-your-roboflow-api-key)).
2. Khi chạy mục 3 của notebook, dán key vào ô được hỏi rồi nhấn Enter.

Không ghi key vào notebook và không đưa key lên repo.

**Cách 2: tự tải.**
1. Mở trang bộ ảnh, chọn **Download Dataset**, định dạng **YOLO v5 PyTorch**, tải file zip về máy.
2. Kéo file zip vào mục Files của Colab.
3. Ghi đường dẫn vào `ZIP_PATH`, ví dụ `ZIP_PATH = "/content/dataset.zip"`.

### Notebook làm gì với dữ liệu

1. Giữ 12 loại biển trong bảng dưới. Biển khác nhưng dễ nhầm được gộp vào 3 nhãn: `P.khac` (cấm khác), `W.khac` (cảnh báo khác), `R.khac` (hiệu lệnh khác). App không báo 3 nhãn này. Một phần ảnh không có biển nào được giữ làm ảnh nền.
2. Sửa 4 nhãn sai: P.103c bị ghi thành P.123a.
3. Kéo ảnh về đúng tỉ lệ, vì ảnh trong bộ bị ép thành hình vuông. Nhóm 181 ảnh tên `image_...` bị ép theo tỉ lệ khác nên bị bỏ ra.
4. Chia lại ảnh theo clip: khoảng 70% để train, 15% `val` để chọn `best.pt`, 15% `test` chỉ để đo. Các clip liền số hay quay cùng một chỗ, nên được chia theo khối, và clip cách khối của phần khác không quá 3 số thì bị bỏ ra.
5. Xoá hình ô tô trên các ảnh P.103c để có thêm ảnh P.123a, vì hai biển này chỉ khác nhau ở chiếc ô tô.
6. Cắt ảnh thật theo vùng nhìn của app, để biển rộng khoảng 28 đến 90 px như khi chạy trên board.
7. Tạo thêm 3.000 ảnh để train: cắt biển thật rồi dán lên ảnh đường khác, kèm vài vật dễ bị báo nhầm như logo, số trên quảng cáo, mặt sau biển. 20% số biển rộng 16 đến 28 px, 55% từ 28 đến 48 px, 25% từ 48 đến 90 px. 40% bị che một phần, 40% nhìn xiên, 25% số ảnh được làm tối như ban đêm, 35% số ảnh bị nhòe chuyển động.
8. Tạo bốn bộ ảnh chỉ để đo từ phần `test`, mỗi bộ 400 ảnh: `far` (biển 28 đến 36 px), `hide` (bị che khoảng 1/3), `night` (ban đêm) và `blur` (nhòe).

Số biển mỗi loại trong bộ ảnh gốc, theo cách chia của bản v2. Từ bản v3a, ảnh được chia khác, mục 5 của notebook in ra bảng mới:

| Mã | Tên biển | Số biển để train (v2) | Số biển để đo (v2) |
|---|---|---|---|
| P.102 | Cấm đi ngược chiều | 217 | 50 |
| P.127 | Tốc độ tối đa cho phép (không đọc con số) | 992 | 249 |
| P.130 | Cấm dừng xe và đỗ xe | 645 | 171 |
| P.131a | Cấm đỗ xe | 547 | 155 |
| P.123b | Cấm rẽ phải | 81 | 18 |
| P.103c | Cấm xe ô tô rẽ trái | 68 | 20 |
| P.124a | Cấm quay đầu xe | 54 | 16 |
| R.302a | Hướng phải đi vòng chướng ngại vật | 200 | 49 |
| W.224 | Đường người đi bộ cắt ngang | 201 | 66 |
| W.207b | Giao nhau với đường không ưu tiên | 186 | 46 |
| W.245a | Đi chậm | 122 | 37 |
| P.123a | Cấm rẽ trái | 7 | 2 |

## Các bước train

### 1. Mở notebook

1. Vào [Google Colab](https://colab.research.google.com), chọn **File → Upload notebook**, đưa lên file `traffic_sign_colab.ipynb`.
2. Chọn **Runtime → Change runtime type → T4 GPU**.

### 2. Sửa thiết lập (mục 1 của notebook)

| Biến | Ý nghĩa | Đang đặt trong notebook |
|---|---|---|
| `ADD_P123A` | Có thêm biển P.123a hay không | `True` |
| `KEEP` | Các mã biển cần nhận. Thứ tự này cũng là thứ tự trong `labels.txt` | 12 loại ở trên |
| `NAMES` | Tên tiếng Việt hiện trên board | |
| `OTHERS` | Ba nhãn cho biển dễ nhầm ngoài `KEEP`. Đặt `{}` nếu không dùng | `P.khac`, `W.khac`, `R.khac` |
| `MIN_SCORES` | Điểm tối thiểu riêng cho từng loại, xem bước 5 | `R.302a: 0.8` |
| `TRAIN_SIZE` | Cạnh ảnh khi train | 416 |
| `EXPORT_SIZES` | Các cỡ xuất cho board. App dùng cỡ 416 | 416, 320 |
| `EPOCHS`, `PATIENCE`, `BATCH` | Số vòng train nhiều nhất, dừng sớm sau bao nhiêu vòng không tốt hơn, số ảnh mỗi lượt | 150, 40, 64 |
| `SAVE_DIR` | Nơi tự lưu tiến độ | để trống, nghĩa là **không lưu** (riêng Kaggle thì tự lưu vào `/kaggle/working/traffic_sign`). Nên đặt một thư mục trên Google Drive |
| `ZIP_PATH` | File zip bộ ảnh tự tải. Để trống thì notebook tải bằng API key | để trống |
| `RESUME_ZIP` | File zip của một lần train dở, phải có `runs/signs/weights/last.pt`. Để trống nếu đã dùng `SAVE_DIR` | để trống |

Nên đặt `SAVE_DIR`, ví dụ `"/content/drive/MyDrive/traffic_sign"`. Colab miễn phí có thể ngắt giữa chừng và xóa hết file trên máy của nó. Colab sẽ hỏi quyền truy cập Google Drive khi chạy ô này.

### 3. Chạy từng mục từ trên xuống

| Mục | Việc | Cần xem |
|---|---|---|
| 2 | Cài công cụ, tải vài GB | Có dòng `train ok` và `rknn ok` |
| 3 | Tải dữ liệu | Nhập API key, hoặc dùng `ZIP_PATH` |
| 4 | Xem dữ liệu | Bảng số lượng và ảnh mẫu của từng loại. Dòng `đã sửa 4 nhãn` |
| 5 | Chia ảnh theo clip, tạo thêm ảnh | Số của các clip trông đúng, clip của phần `test` cách clip train trên 3 số, không có dòng `CẢNH BÁO` nào ngoài P.123a, P.123b và `R.khac` (với bản v3b, `val` luôn thiếu P.123b). Nếu `val` hoặc `test` thiếu loại khác thì khoan train, vì `val` dùng để chọn `best.pt` và `MIN_SCORES`. Khung xanh phải nằm đúng trên biển |
| 6 | Train | Bản v3b dừng sớm ở vòng 138, tốt nhất ở vòng 98, mất 1 giờ 19 phút trên Kaggle T4. Nên đặt `SAVE_DIR`, vì Colab miễn phí có thể ngắt trước khi xong |
| 7 | Đo độ chính xác | Xem mAP50 của từng loại biển trong bộ `test_view`, không chỉ số chung |
| 8 | Chuyển sang file cho board | Có dòng `OK` cho mỗi cỡ |
| 9 | Tải `traffic_sign_model.zip` | Có `SAVE_DIR` thì file cũng được chép vào đó |

Các tham số train là mặc định của YOLOv5 ([hyp.scratch-low.yaml](https://github.com/airockchip/yolov5/blob/d25a07534c14f44296f9444bab2aa5c601cdaaab/data/hyps/hyp.scratch-low.yaml)), chỉ khác hai điểm, và không nên đổi lại:
- `fliplr: 0`: không lật ngang ảnh, vì lật thì biển cấm rẽ trái thành cấm rẽ phải.
- `--noautoanchor`: app trên board dùng bộ anchor mặc định.

### Chạy trên Kaggle thay cho Colab

Dùng khi Colab hết lượt GPU. Cùng một notebook, tự nhận ra Kaggle.

1. Đăng nhập [Kaggle](https://www.kaggle.com), xác minh số điện thoại trong **Settings**. Kaggle cần bước này mới cho dùng GPU và mạng.
2. Tạo dataset riêng tư từ file zip của bộ ảnh (xem "Cách 2: tự tải"). Kaggle tự giải nén, nên không cần `ZIP_PATH` và không cần API key.
3. Tạo notebook, chọn **File → Import Notebook**, đưa file `traffic_sign_colab.ipynb` lên. Gắn dataset ở bước 2 bằng **Add Input**. Trong **Settings**, chọn **Accelerator → GPU T4** và bật **Internet**.
4. Bấm **Save Version → Save & Run All**. Kaggle chạy nền, có thể đóng trình duyệt. Chạy xong, file `traffic_sign_model.zip` nằm trong mục **Output**.

Trên Kaggle chưa hỗ trợ train tiếp: mỗi lần **Save & Run All** mất khoảng 1 giờ 40 phút và bắt đầu với `/kaggle/working` trống, nên sẽ train lại từ vòng 0. Nếu lỗi sau khi train, `best.pt` có thể vẫn nằm trong **Output** của lần chạy đó, ở `traffic_sign/weights/`. Tải nó về trước khi chạy lại.

### 4. Khi bị ngắt giữa chừng

Trên Colab, mở lại notebook, giữ nguyên mọi thiết lập và `SAVE_DIR`, rồi chạy lại từ đầu. Bước train tự chạy tiếp từ vòng đã lưu. Nếu thiết lập khác lần trước, notebook sẽ dừng và báo chỗ khác. Muốn train mới thì đổi sang `SAVE_DIR` khác.

### 5. Chọn điểm tối thiểu

App bỏ qua kết quả có điểm dưới 0,4. Loại nào hay báo nhầm thì đặt mức cao hơn trong `MIN_SCORES`.

Cách chọn: chạy model trên ảnh `val_view`, xem điểm của các lần nhận đúng và các lần báo nhầm của loại đó, rồi chọn mức bỏ được nhiều lần nhầm mà ít mất lần đúng. Với model v2, mức 0,8 của R.302a giảm báo nhầm từ 15 xuống 1. Với biển từ 28 px, là cỡ app dùng, mức này giữ 165 trong 166 lần nhận đúng. Tính mọi cỡ thì giữ 255 trong 279. Các số này đo trên board, với cả bốn bộ ảnh đo.

Mức 1 nghĩa là app không bao giờ báo loại đó. Notebook tự ghi mức này cho `P.khac`, `W.khac` và `R.khac`.

**Train model mới thì phải đo và chọn lại số này.**

### 6. Thử trên board

Giải nén `traffic_sign_model.zip`. Thử trước khi nạp firmware, thay `ANH.ppm` bằng một ảnh trong `test/416`:

```bash
adb push signs_416.rknn labels.txt test/416/ANH.ppm /tmp/
```

```bash
adb shell '. /etc/profile.d/RkEnv.sh; killall rkipc traffic_sign; sleep 4; cd /tmp; traffic_sign -p 0 -m signs_416.rknn -l labels.txt ANH.ppm'
```

App in ra một dòng `det` cho mỗi biển nhận được. `-p 0` để không bỏ qua biển nhỏ dưới 28 px. Thử xong thì khởi động lại board.

### 7. Đưa vào app

1. Chép `signs_416.rknn` và `labels.txt` vào `project/app/traffic_sign/model/`. Hai file phải cùng một lần train, vì thứ tự loại biển phải khớp.
2. Chép `best.pt`, `results.csv`, `results.png` và `confusion_matrix.png` vào `TraningModel/last_training/`, thay file cũ.
3. Build lại bằng `./build.sh app` rồi `./build.sh firmware`, sau đó nạp `output/image/update.img`. Việc nạp xóa dữ liệu trên board.

## Dùng lại `best.pt`

**Xuất lại file cho board, không train:**
1. File `best.pt` hiện tại chỉ có 12 loại, nên phải dùng [notebook bản v2](https://github.com/MinhNV-git/luckfox-pico/blob/f991213/TraningModel/traffic_sign_colab.ipynb). Để trống `SAVE_DIR` và `RESUME_ZIP`, giữ nguyên `KEEP`, rồi chạy mục 1 đến 5.
2. Đưa 4 file trong `last_training/` vào mục Files của Colab, rồi chạy ô này:

   ```python
   import pathlib, shutil
   run = pathlib.Path("/content/runs/signs")
   (run / "weights").mkdir(parents=True, exist_ok=True)
   shutil.copy("/content/best.pt", run / "weights")
   for f in ("results.csv", "results.png", "confusion_matrix.png"):
       shutil.copy("/content/" + f, run)
   ```

3. Chạy tiếp từ mục 6. Bước train sẽ báo `đã train xong từ trước, bỏ qua bước train`.

**Train một lần mới, bắt đầu từ model này:** không làm với `best.pt` của bản v2, vì số loại khác nhau và model đó có thể đã học ảnh nay nằm trong phần `test`. Với `best.pt` của bản v3a: đưa `best.pt` lên Colab, đặt `SAVE_DIR` mới, rồi ở mục 6 đổi `--weights yolov5n.pt` thành `--weights /content/best.pt`. Đây là lần train mới từ vòng 0, không phải chạy tiếp lần cũ. Cách này chưa được chạy thử.

## Thêm loại biển hoặc thêm ảnh

- **Thêm loại đã có trong bộ ảnh:** thêm mã vào `KEEP` và tên vào `NAMES`. Bảng ở mục 4 của notebook liệt kê đủ 59 loại. Loại có dưới 100 biển thường nhận kém.
- **Thêm ảnh của bạn:** gắn nhãn theo định dạng YOLOv5, thêm vào thư mục `train` của bộ ảnh đã tải, giữ đúng số thứ tự loại biển trong `data.yaml`, nén lại rồi dùng `ZIP_PATH`. Ảnh mới phải được kéo cho khớp tỉ lệ của bộ gốc, xem [cách làm](CHI_TIET_TRAIN.md#63-thêm-ảnh-mới).

## Kết quả của model v2 đang dùng

mAP50 ở cỡ 416, lấy từ mục 7 của notebook trên Colab, trước khi chuyển sang file cho board. Thư mục này không lưu riêng các số đó:

| `val` (ảnh thật) | `far` (biển nhỏ) | `hide` (bị che) | `night` (ban đêm) |
|---|---|---|---|
| 0,879 | 0,953 | 0,934 | 0,961 |

- Ba bộ sau là ảnh ghép nên số cao hơn thực tế. Bộ `val` cũng được dùng để chọn `best.pt`, nên số của nó hơi lạc quan.
- `results.csv` đo gộp cả bốn bộ, nên số cuối (0,941) khác bảng trên.
- Biển còn yếu khi thử qua camera: P.123b, P.103c, W.245a và P.123a. Cần thêm ảnh thật của các biển này.

## Nguồn và giấy phép

| Thứ | Nguồn | Giấy phép |
|---|---|---|
| Bộ ảnh | [Roboflow, phiên bản 6](https://universe.roboflow.com/vietnam-traffic-sign-detection/vietnam-traffic-sign-detection-2i2j8/dataset/6) | Public Domain, theo trang của bộ ảnh |
| Code train | [airockchip/yolov5, commit d25a075](https://github.com/airockchip/yolov5/tree/d25a07534c14f44296f9444bab2aa5c601cdaaab) | GPL-3.0 |
| Model khởi đầu `yolov5n.pt` | [YOLOv5 v7.0](https://github.com/ultralytics/yolov5/releases/tag/v7.0), tự tải khi train | xem trang nguồn |
| Chuyển sang file cho board | [rknn-toolkit2 1.6.0](https://github.com/airockchip/rknn-toolkit2/tree/v1.6.0) | xem trang nguồn |

Xem các giấy phép này trước khi dùng model cho sản phẩm thương mại.
