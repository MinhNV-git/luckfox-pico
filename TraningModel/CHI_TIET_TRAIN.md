# Giải thích chi tiết: code train, đầu ra và cách train tiếp

[README.md](README.md) hướng dẫn thao tác. File này giải thích code lấy từ đâu, từng phần làm gì, vì sao viết như vậy, và đầu ra được xử lý thế nào cho đến khi chạy trên board.

1. [Toàn bộ quá trình](#1-toàn-bộ-quá-trình)
2. [Code lấy từ đâu](#2-code-lấy-từ-đâu)
3. [Từng phần của notebook](#3-từng-phần-của-notebook)
4. [Đầu ra được xử lý thế nào](#4-đầu-ra-được-xử-lý-thế-nào)
5. [Train từ đầu](#5-train-từ-đầu)
6. [Train lần tiếp theo](#6-train-lần-tiếp-theo)
7. [Build app và firmware từ đầu](#7-build-app-và-firmware-từ-đầu)

## 1. Toàn bộ quá trình

```text
Bộ ảnh Roboflow (3.680 ảnh, 59 loại biển)
   |  mục 3, 4, 5 của notebook: tải, sửa nhãn, chọn 12 loại, sửa tỉ lệ ảnh
   v
/content/signs  +  4.000 ảnh tạo thêm để train, 1.200 ảnh tạo thêm để đo
   |  mục 6: train.py của YOLOv5, bắt đầu từ yolov5n.pt, 100 vòng
   v
best.pt  (3,8 MB)
   |  mục 7: val.py đo độ chính xác
   |  mục 8: export.py đổi sang ONNX
   v
signs_416.onnx  (7,1 MB, số thực 32 bit)
   |  mục 8: rknn-toolkit2 đổi sang số nguyên 8 bit cho RV1103
   v
signs_416.rknn  (2,0 MB)  +  labels.txt
   |  chép vào project/app/traffic_sign/model, build firmware
   v
App traffic_sign trên board: camera -> NPU -> giải mã -> lọc -> dòng "sign ..."
```

## 2. Code lấy từ đâu

Code trong notebook gồm hai loại: phần viết riêng cho dự án này, và các công cụ có sẵn mà notebook tải về rồi gọi.

| Phần | Nguồn |
|---|---|
| Tải dữ liệu (mục 3) | Viết riêng. Gọi API xuất dữ liệu của Roboflow, dạng `api.roboflow.com/<workspace>/<bộ ảnh>/<phiên bản>/yolov5pytorch` |
| Chọn biển, sửa nhãn, chia ảnh, sửa tỉ lệ (mục 4, 5) | Viết riêng, dùng thư viện Pillow và PyYAML |
| Tạo thêm ảnh biển nhỏ, bị che, ban đêm (mục 5) | Viết riêng, dùng NumPy và Pillow. Cách làm là cắt vật thể rồi dán lên ảnh khác, thường gọi là copy-paste |
| Tự lưu và train tiếp (mục 6) | Viết riêng. Việc nạp lại trạng thái train là chức năng `--resume` có sẵn của YOLOv5 |
| `train.py`, `val.py`, `export.py` | Có sẵn trong [airockchip/yolov5](https://github.com/airockchip/yolov5/tree/d25a07534c14f44296f9444bab2aa5c601cdaaab), là YOLOv5 v7.0 được Rockchip sửa cho NPU |
| Thiết lập train `hyp_signs.yaml` | File [hyp.scratch-low.yaml](https://github.com/airockchip/yolov5/blob/d25a07534c14f44296f9444bab2aa5c601cdaaab/data/hyps/hyp.scratch-low.yaml) của YOLOv5, chỉ sửa `fliplr` |
| Model khởi đầu `yolov5n.pt` | [YOLOv5 v7.0](https://github.com/ultralytics/yolov5/releases/tag/v7.0), đã được train trước trên bộ ảnh COCO |
| `to_rknn.py` (mục 8) | Viết riêng, theo đúng các bước của [convert.py mẫu của Rockchip](https://github.com/airockchip/rknn_model_zoo/blob/v1.6.0/examples/yolov5/python/convert.py) |

Notebook cố định phiên bản của YOLOv5 (theo mã commit), của rknn-toolkit2 (1.6.0) và của phần lớn thư viện quan trọng, để lần sau chạy lại vẫn ra cùng một cách làm.

**Vì sao dùng YOLOv5 của Rockchip, không dùng bản gốc:**
- Bản này thay hàm kích hoạt SiLU bằng ReLU, chạy nhanh hơn trên NPU. Vì thay hàm này nên phải train lại, không dùng thẳng `yolov5n.pt` được.
- Khi xuất với `--rknpu`, phần tính khung hình cuối cùng được bỏ khỏi model, vì phần đó không hợp với số nguyên 8 bit. App trên board tự tính phần này.

### Các phiên bản notebook

[Bản ở commit 1671dd4](https://github.com/MinhNV-git/luckfox-pico/blob/1671dd4d6094f064065d8cf84d685735460ade84/project/app/traffic_sign/train/traffic_sign_colab.ipynb) là bản đã chạy để ra model hiện tại. Bản trong thư mục này sửa thêm 4 ô, không ô nào đổi cách tạo ảnh hay cách train:

| Ô | Thay đổi |
|---|---|
| `c02` | Thêm `MIN_SCORES` |
| `c08` | Cảnh báo nếu không sửa đúng 4 nhãn |
| `c13` | Từ chối train tiếp khi thiết lập hoặc dữ liệu khác lần đã lưu |
| `c20` | Ghi điểm tối thiểu vào `labels.txt` |

Tên ô là phần sau `scrollTo=` trong link Colab. Ví dụ `scrollTo=c15` là ô đo độ chính xác ở mục 7.

## 3. Từng phần của notebook

### Mục 1, ô `c02`: thiết lập

Chỉ có các biến, giải thích trong README. Thứ tự trong `KEEP` rất quan trọng: loại đứng đầu là số 0, tiếp theo là số 1. Model chỉ biết các con số này. `labels.txt` nối số với tên, nên phải cùng thứ tự.

### Mục 2, ô `c04`: cài công cụ

Tạo hai môi trường Python 3.10 riêng, vì hai công cụ cần các phiên bản thư viện không hợp nhau:
- `env_train`: PyTorch 2.1.2, dùng để train và xuất ONNX.
- `env_rknn`: rknn-toolkit2 1.6.0, dùng để đổi sang file cho board. Phiên bản này khớp với thư viện NPU trên board.

Hai dòng kiểm tra cuối ô in `train ok` và `rknn ok`. Nếu chưa chọn GPU, ô sẽ dừng ngay ở đây.

### Mục 3, ô `c06`: tải dữ liệu

1. Hỏi API key bằng `getpass`, nên key không hiện trên màn hình và không lưu vào notebook.
2. Hỏi Roboflow link tải. Roboflow có thể cần thời gian tạo file, nên code hỏi lại mỗi 5 giây, tối đa 60 lần.
3. Tải file zip rồi giải nén vào `/content/raw`.

Trong `/content/raw`, mỗi ảnh có một file `.txt` cùng tên. Mỗi dòng là một biển:

```text
<số loại> <tâm x> <tâm y> <rộng> <cao>
```

Bốn số sau tính theo tỉ lệ từ 0 đến 1 so với ảnh, nên đổi cỡ ảnh không làm sai nhãn.

### Mục 4 và 5, ô `c08`, `c09`, `c11`: chuẩn bị dữ liệu

| Hàm | Việc | Vì sao |
|---|---|---|
| `read_names`, `read_boxes`, `load_items` | Đọc tên loại, nhãn và danh sách ảnh | Nhãn dạng đa giác được đổi thành khung chữ nhật |
| `fix_labels` | Đổi 4 nhãn P.123a thành P.103c | Bốn biển này thật ra là cấm ô tô rẽ trái |
| `choose` | Lấy các loại trong `KEEP` | Báo lỗi nếu gõ sai mã biển |
| `split_of` | Chia ảnh train và ảnh đo | Giữ cách chia có sẵn của bộ ảnh |
| `round_sign_aspect` | Đo tỉ lệ rộng/cao của biển tròn | Kết quả 0,56 cho thấy ảnh 16:9 đã bị ép thành hình vuông |
| `copy_image` | Kéo ảnh về tỉ lệ đúng | Camera trên board nhìn biển tròn là tròn, ảnh train cũng phải vậy |
| `build` | Ghi bộ ảnh mới vào `/content/signs` | Đánh số lại loại biển từ 0, thêm tối đa 40% ảnh không có biển cần nhận để model bớt báo nhầm |

Ảnh `test` của bộ gốc được gộp vào phần train, vì nhiều loại biển có quá ít ảnh.

### Mục 5, ô `hard0` và `hard1`: tạo thêm ảnh

Model cũ kém với biển nhỏ và biển bị che, trong khi bộ ảnh có ít trường hợp này. Mỗi ảnh mới được tạo như sau:

1. Chọn ngẫu nhiên một ảnh đường thật làm nền.
2. Khoảng 25% số ảnh được làm tối, ngả vàng và thêm nhiễu để giống ban đêm (`darken`).
3. Chọn 1 đến 4 biển đã cắt từ ảnh khác. Biển phải rõ, không bị ảnh cắt mất và không chồng biển khác.
4. Thu nhỏ biển. 75% có bề rộng từ 12 đến 36 px, còn lại lớn hơn (`paste`).
5. Khoảng 30% bị bóp ngang để giống nhìn từ bên cạnh.
6. Khoảng 40% bị che từ 20 đến 40% diện tích, mép che không đều như lá cây hoặc xe (`cover`).
7. Dán theo đúng hình của biển, tròn hoặc tam giác, để không dính nền cũ (`sign_mask`).
8. Ghi nhãn cho biển vừa dán.

Ảnh còn có biển loại khác, cờ đỏ và đuôi xe **không ghi nhãn** (`decoy`), để model học rằng đó không phải biển cần nhận. Bộ ảnh chỉ có vài biển P.123a, nên code vẽ thêm P.123a và P.123b theo hình chuẩn (`draw_turn`).

Hai điểm giữ cho việc đo đúng:
- Biển và nền của bộ đo chỉ lấy từ phần `val`, không lấy từ phần train.
- Số ngẫu nhiên được cố định (`seed`), nên chạy lại với cùng dữ liệu và thiết lập sẽ ra cùng nhãn. Nhờ đó mới train tiếp được trên máy Colab khác.

### Mục 6, ô `c13`: train

Ô này làm bốn việc:

1. **Sửa thiết lập train:** đổi `fliplr` từ 0,5 thành 0.
2. **Lấy lại lần train dở** nếu có (`restore`), rồi kiểm tra có đúng thiết lập và dữ liệu không (`check_settings`).
3. **Tự lưu:** một luồng chạy nền chép file mới sang `SAVE_DIR`, 20 giây kiểm tra một lần (`keep_saving`). File được chép sang tên tạm rồi mới đổi tên, để không bị hỏng nếu Colab ngắt giữa lúc chép.
4. **Gọi `train.py`:**

```bash
python train.py --weights yolov5n.pt --data /content/signs/data.yaml --hyp /content/hyp_signs.yaml \
  --img 416 --batch 64 --epochs 100 --patience 25 --noautoanchor --workers 2 \
  --project /content/runs --name signs --exist-ok --cache ram
```

| Tham số | Ý nghĩa |
|---|---|
| `--weights yolov5n.pt` | Bắt đầu từ model đã biết nhận vật thể nói chung |
| `--data` | Danh sách thư mục ảnh và tên loại biển |
| `--img 416` | Cỡ ảnh đưa vào model, bằng cỡ dùng trên board |
| `--batch 64` | Số ảnh học cùng lúc. Giảm nếu GPU hết bộ nhớ |
| `--epochs 100` | Số lần học qua toàn bộ ảnh |
| `--patience 25` | Dừng sớm nếu 25 vòng liền không tốt hơn |
| `--noautoanchor` | Giữ bộ khung mẫu mặc định, vì app dùng đúng bộ đó |
| `--cache ram` | Giữ ảnh trong RAM. Lần trước mỗi vòng giảm từ khoảng 2,5 phút còn khoảng 0,9 phút |

Trong một vòng, YOLOv5 trộn ngẫu nhiên các ảnh, dự đoán, so với nhãn để tính ba sai số (vị trí khung, có biển hay không, loại biển), rồi chỉnh trọng số. Hết vòng, nó đo trên cả bốn bộ ảnh đo gộp lại (`val`, `far`, `hide`, `night`) và ghi một dòng vào `results.csv`. Việc chọn `best.pt` và dừng sớm cũng dựa trên số đo gộp này.

### Mục 7, ô `c15`: đo độ chính xác

Gọi `val.py` cho hai cỡ ảnh và bốn bộ đo, tất cả 8 lần. Kết quả in ra màn hình, một dòng cho mỗi loại biển:

| Cột | Ý nghĩa |
|---|---|
| P (precision) | Trong các lần báo có biển, bao nhiêu phần là đúng |
| R (recall) | Trong các biển có thật, bao nhiêu phần được tìm thấy |
| mAP50 | Điểm tổng hợp của P và R, khung trùng ít nhất 50% được tính là đúng |
| mAP50-95 | Như trên nhưng đòi khung khớp chặt hơn |

Ô này chỉ đo, không đổi model.

## 4. Đầu ra được xử lý thế nào

### 4.1. Sau khi train

Kết quả nằm trong `/content/runs/signs`:

| File | Dùng để |
|---|---|
| `weights/best.pt` | Vòng có điểm cao nhất. Điểm = 0,1 × mAP50 + 0,9 × mAP50-95. **Dùng file này cho các bước sau** |
| `weights/last.pt` | Vòng mới nhất, dùng để train tiếp khi bị ngắt |
| `results.csv`, `results.png` | Số liệu từng vòng |
| `confusion_matrix.png` | Loại nào bị nhầm với loại nào |
| `opt.yaml`, `hyp.yaml` | Thiết lập đã dùng |

Trong lúc train, `last.pt` còn chứa trạng thái của bộ tối ưu và số vòng, nên nặng khoảng 15 MB. Khi train xong, YOLOv5 xóa phần này, file còn 3,8 MB và không chạy tiếp bằng `--resume` được nữa.

**Đọc kết quả:** nếu sai số train tiếp tục giảm mà mAP trong `results.csv` đứng yên hoặc giảm, model bắt đầu học thuộc ảnh, train thêm không có ích. Lần gần nhất, mAP50 gần như đứng yên từ khoảng vòng 80.

### 4.2. Từ `best.pt` sang ONNX (ô `c18`)

```bash
python export.py --rknpu --weights signs_416.pt --imgsz 416 --include onnx
```

Model nhận ảnh 416 × 416 và trả về 3 bảng số:

| Bảng | Dùng cho | Kích thước |
|---|---|---|
| 1 | Biển nhỏ, mỗi ô rộng 8 px | 51 × 52 × 52 |
| 2 | Biển vừa, mỗi ô rộng 16 px | 51 × 26 × 26 |
| 3 | Biển lớn, mỗi ô rộng 32 px | 51 × 13 × 13 |

Số 51 = 3 khung mẫu × (4 số vị trí + 1 điểm có biển + 12 loại). Thêm một loại biển thì số này tăng 3.

`export.py` cũng ghi kích thước 9 khung mẫu ra `RK_anchors.txt`. Notebook dừng nếu chúng khác bộ mặc định, vì app sẽ tính sai vị trí biển.

### 4.3. Từ ONNX sang RKNN (ô `c17`, `c18`)

NPU của RV1103 tính bằng số nguyên 8 bit, nên phải đổi các số thực sang khoảng từ -128 đến 127:

1. Notebook lấy ngẫu nhiên 150 ảnh train, thu về 416 × 416 và thêm viền xám (114, 114, 114), giống cách app chuẩn bị ảnh.
2. `to_rknn.py` cho các ảnh này chạy qua model để biết mỗi lớp có giá trị trong khoảng nào, rồi chọn cách đổi số.
3. Phép chia 255 được đưa vào trong model (`mean_values`, `std_values`), nên app đưa thẳng ảnh RGB từ 0 đến 255.

File giảm từ 7,1 MB còn 2,0 MB.

### 4.4. Đóng gói (ô `c20`)

`traffic_sign_model.zip` gồm:

| Trong zip | Dùng để |
|---|---|
| `signs_416.rknn`, `signs_320.rknn` | Chạy trên board. App dùng cỡ 416 |
| `signs_416.onnx`, `signs_320.onnx` | Chạy thử trên PC |
| `labels.txt` | Tên 12 loại, đúng thứ tự, kèm điểm tối thiểu nếu có |
| `best.pt`, `results.csv`, hai biểu đồ | Lưu lại, dùng cho lần sau |
| `test/` | Vài ảnh PPM để thử trên board |
| `sets/` | Bốn bộ ảnh đo có nhãn, để so model mới với model cũ |

Ví dụ một dòng `labels.txt` có điểm tối thiểu (giữa tên và số là phím Tab):

```text
R.302a Hướng phải đi vòng chướng ngại vật	0.8
```

### 4.5. App trên board dùng model thế nào

Code nằm ở [main.cpp](../project/app/traffic_sign/src/main.cpp) và [yolo_decode.cpp](../project/app/traffic_sign/src/yolo_decode.cpp).

1. **Lấy hình:** camera cho hình 1440 × 1080. App lần lượt xem bốn vùng cạnh nhau, đủ bề ngang của hình, mỗi vùng bằng 1/3 chiều rộng và 1/3 chiều cao. Mỗi hình chỉ xem một vùng, nên thêm vùng không làm NPU chạy lâu hơn.
2. **Chuẩn bị ảnh:** phần cứng RGA cắt vùng, đổi màu, thu về 416 × 416 có viền xám.
3. **Chạy NPU:** khoảng 24 ms mỗi hình.
4. **Giải mã** (`decode_head`): đổi số 8 bit về số thực bằng `(q - zp) × scale`, rồi tính khung:

   ```text
   tâm x = (2 × x - 0,5 + cột) × cỡ ô
   tâm y = (2 × y - 0,5 + hàng) × cỡ ô
   rộng  = (2 × w)² × rộng của khung mẫu
   cao   = (2 × h)² × cao của khung mẫu
   điểm  = điểm có biển × điểm của loại
   ```

5. **Lọc trong một hình**, theo đúng thứ tự này:
   - Lấy mọi kết quả có điểm từ 0,3, thấp hơn ngưỡng 0,4 một chút để còn so sánh ở bước sau.
   - Các khung chồng nhau chỉ giữ khung điểm cao nhất (`nms`).
   - Nếu hai loại tại cùng chỗ có điểm chênh dưới 0,1 thì bỏ, vì chưa chắc là biển nào. Ví dụ 0,42 và 0,35 thì bỏ cả hai.
   - Bỏ kết quả có điểm dưới 0,4.
   - Bỏ biển có cạnh dài dưới 28 px trong ảnh model (`drop_small`).
   - Bỏ kết quả dưới điểm tối thiểu riêng của loại (`drop_weak`).
6. **Lọc theo thời gian** (`SignFilter`): biển phải xuất hiện ít nhất 3 lần trong 9 hình gần nhất. Biển đã báo thì không báo lại cho đến khi vắng mặt 20 hình. Hai số 9 và 20 là khi xem bốn vùng, ít vùng hơn thì nhỏ hơn.
7. **In kết quả:** `sign <mã và tên> score=<điểm> box=<vị trí trong hình camera>`.

App tự đếm số loại từ model và so với `labels.txt`. Nếu hai số khác nhau, app báo lỗi và dừng. Nếu cùng số lượng nhưng sai thứ tự thì app **không biết được**, và sẽ gọi sai tên biển. Vì vậy luôn chép hai file của cùng một lần train.

## 5. Train từ đầu

"Từ đầu" có hai nghĩa, dự án dùng cách A.

### A. Lần train mới, bắt đầu từ `yolov5n.pt` (nên dùng)

1. Làm theo các bước trong [README.md](README.md#các-bước-train).
2. Đặt `SAVE_DIR` là một thư mục mới hoặc trống, để `RESUME_ZIP` trống. Nếu máy Colab đó vừa train xong một lần, xóa thêm `/content/runs/signs`, nếu không mục 6 sẽ bỏ qua bước train.
3. Chạy mọi mục từ trên xuống. Mục 6 bắt đầu từ vòng 0.

`yolov5n.pt` đã biết nhận cạnh, màu và hình khối từ bộ ảnh COCO. Lần trước, 343 trong 349 nhóm trọng số được dùng lại. Sáu nhóm còn lại là lớp cuối, phải học mới vì số loại khác nhau (80 loại của COCO và 12 loại biển).

### B. Từ trọng số ngẫu nhiên

Ở mục 6, đổi `--weights yolov5n.pt` thành `--weights '' --cfg models/yolov5n.yaml`. Model chưa biết gì, nên cần nhiều ảnh và nhiều vòng hơn hẳn. Với vài nghìn ảnh, kết quả thường kém hơn cách A. Dự án **chưa chạy thử** cách này và không khuyên dùng.

## 6. Train lần tiếp theo

Chọn theo tình huống:

| Tình huống | Cách làm |
|---|---|
| Lần train bị ngắt giữa chừng | 6.1 Chạy tiếp |
| Đã xong 100 vòng, muốn train thêm vòng | 6.2 Lần train mới từ `best.pt` |
| Có thêm ảnh, giữ nguyên các loại biển | 6.2 hoặc 5A, rồi so sánh |
| Thêm, bớt hoặc đổi thứ tự loại biển | 5A |

### 6.1. Chạy tiếp lần bị ngắt

Cần `last.pt` của lần **chưa xong**. Model, bộ tối ưu và số vòng đều được nạp lại.

- **Có `SAVE_DIR`:** mở lại notebook, giữ nguyên mọi thiết lập, chạy lại từ đầu. Mục 6 tự lấy file từ `SAVE_DIR` và chạy `train.py --resume`.
- **Chỉ có file zip:** ghi đường dẫn vào `RESUME_ZIP`. Trong zip phải có `runs/signs/weights/last.pt`, `runs/signs/opt.yaml`, và một trong hai file `runs/signs/settings.json` hoặc `signs/labels.txt`. Thiếu cả hai thì notebook dừng, vì không biết lần train đó dùng những loại biển nào.

Vẫn phải chạy lại mục 2 đến 5, vì máy Colab mới không còn ảnh. Kiểm tra dòng `Resuming training from ... from epoch N to 100 total epochs`: N phải là vòng đã lưu, không phải 0.

Model hiện tại được train theo cách này: dừng sau 28 vòng, rồi chạy tiếp từ file zip cho đến vòng 100.

### 6.2. Lần train mới từ `best.pt`

1. Đưa `last_training/best.pt` lên Colab, thành `/content/best.pt`.
2. Đặt `SAVE_DIR` là thư mục mới, để `RESUME_ZIP` trống. Nếu máy Colab đó đã có `/content/runs/signs`, xóa thư mục này. Nếu không, mục 6 bỏ qua bước train và bạn nhận lại model cũ.
3. Giữ nguyên `KEEP`, cả thứ tự.
4. Ở mục 6, trong dòng `train.py` có `--weights yolov5n.pt`, đổi thành `--weights /content/best.pt`.
5. Có thể giảm `EPOCHS` xuống khoảng 30 đến 50, vì model đã biết các biển này.
6. Chạy từ trên xuống. Dòng `Transferred 349/349 items` cho biết toàn bộ trọng số đã được dùng lại.

Cách này **chưa được chạy thử** trong dự án. Con số 30 đến 50 vòng là ước lượng, hãy xem biểu đồ để quyết định.

### 6.3. Thêm ảnh mới

Nên ưu tiên các biển còn yếu: P.123b, P.103c, W.245a và P.123a.

1. **Chụp ảnh** bằng chính camera của board thì sát thực tế nhất. Khi board đang ở chế độ xem camera, lệnh sau lưu mỗi giây một ảnh:

   ```bash
   adb forward tcp:5554 tcp:554
   ```

   ```bash
   ffmpeg -rtsp_transport tcp -i rtsp://127.0.0.1:5554/live/0 -vf fps=1 anh_%04d.jpg
   ```

2. **Gắn nhãn** bằng công cụ xuất được định dạng YOLOv5, ví dụ Roboflow. Khoanh sát mép biển, và khoanh **mọi** biển thuộc 12 loại có trong ảnh. Biển bị bỏ sót sẽ dạy model rằng đó không phải biển.
3. **Khớp số loại:** số trong file nhãn phải theo `data.yaml` của bộ ảnh Roboflow (59 loại), không phải theo `labels.txt` (12 loại).
4. **Khớp tỉ lệ:** notebook coi mọi ảnh đều bị ép như bộ gốc. Vì vậy phải kéo chiều cao của ảnh mới lên 16/9 lần trước khi thêm vào. Nhãn giữ nguyên:

   ```python
   from PIL import Image
   im = Image.open("anh.jpg")
   im.resize((im.width, round(im.height * 16 / 9))).save("anh_moi.jpg", quality=95)
   ```

5. **Thêm vào bộ ảnh:** giải nén bộ ảnh đã tải, chép ảnh vào `train/images`, nhãn vào `train/labels`. Để riêng khoảng 10 đến 20% ảnh mới vào `valid/`. Các ảnh chụp cùng một chỗ phải nằm cùng một bên, nếu không kết quả đo sẽ cao giả.
6. **Nén lại**, đưa lên Colab và ghi đường dẫn vào `ZIP_PATH`.

### 6.4. So sánh trước khi thay model cũ

1. Đo cả hai model trên **cùng một** bộ ảnh `val`, tốt nhất là bộ mới. Số trong `results.csv` của hai lần train với dữ liệu khác nhau thì không so được.
2. Xem từng loại biển, không chỉ số chung. Model mới có thể khá hơn ở biển nhỏ nhưng kém đi ở một loại khác.
3. Đếm cả số lần báo nhầm, không chỉ số lần nhận đúng.
4. Đo lại bằng file `.rknn` trên board, vì đổi sang 8 bit làm điểm thay đổi.
5. Chọn lại `MIN_SCORES`.
6. Thử qua camera, rồi mới chép model vào app.

## 7. Build app và firmware từ đầu

Phần này chạy trên máy Linux có Docker, không cần Colab.

**1. Lấy code.** Repo chứa cả SDK nên khá nặng:

```bash
git clone -b app/traffic-sign-retrain https://github.com/MinhNV-git/luckfox-pico.git
```

```bash
cd luckfox-pico
```

**2. Chọn cấu hình board** (Pico Plus, có app nhận diện):

```bash
ln -sf project/cfg/BoardConfig_IPC/BoardConfig-SPI_NAND-Buildroot-RV1103_Luckfox_Pico_Plus-EDGE_AI.mk .BoardConfig.mk
```

**3. Build toàn bộ:**

```bash
docker run --rm -u $(id -u):$(id -g) -e HOME=/tmp -v $PWD:$PWD -w $PWD luckfoxtech/luckfox_pico:1.0 ./build.sh all
```

**4. Những lần sau, nếu chỉ đổi app hoặc model:**

```bash
docker run --rm -u $(id -u):$(id -g) -e HOME=/tmp -v $PWD:$PWD -w $PWD luckfoxtech/luckfox_pico:1.0 bash -c './build.sh app && ./build.sh firmware'
```

**5. Nạp vào board.** Việc này **xóa toàn bộ dữ liệu trên board**. Rút USB, giữ nút BOOT, cắm lại rồi thả nút, sau đó chạy:

```bash
tools/linux/Linux_Upgrade_Tool/upgrade_tool uf output/image/update.img
```

**6. Chạy app.** Khi bật nguồn, board chạy chương trình xem camera. Lệnh sau tắt nó và chạy app:

```bash
adb shell '. /etc/profile.d/RkEnv.sh; killall rkipc; sleep 4; setsid traffic_sign >/tmp/sign.log 2>&1 </dev/null & sleep 6'
```

```bash
adb wait-for-device shell 'tail -f /tmp/sign.log'
```

Lưu ý:
- `./build.sh clean` xóa `.BoardConfig.mk`, phải làm lại bước 2.
- Build có thể làm thay đổi vài file có sẵn trong git (`hostapd`, `librkwifibt.so`). Dùng `git checkout` để trả lại, không commit chúng.
- Bước 2 đến 6 đã dùng trên máy phát triển. Việc build từ một bản clone hoàn toàn mới chưa được thử.
