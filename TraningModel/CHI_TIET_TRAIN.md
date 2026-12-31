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
   |  mục 3, 4, 5 của notebook: tải, sửa nhãn, 12 loại + 3 nhãn "khác", sửa tỉ lệ ảnh,
   |  chia train / val / test theo clip
   v
/content/signs  +  ảnh cắt theo vùng nhìn của app  +  3.000 ảnh dán thêm biển để train
   |  mục 6: train.py của YOLOv5, bắt đầu từ yolov5n.pt, nhiều nhất 150 vòng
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

[Bản ở commit 1671dd4](https://github.com/MinhNV-git/luckfox-pico/blob/1671dd4d6094f064065d8cf84d685735460ade84/project/app/traffic_sign/train/traffic_sign_colab.ipynb) là bản đã chạy để ra model hiện tại. [Bản ở commit f991213](https://github.com/MinhNV-git/luckfox-pico/blob/f991213/TraningModel/traffic_sign_colab.ipynb) sửa thêm 4 ô, không ô nào đổi cách tạo ảnh hay cách train:

| Ô | Thay đổi |
|---|---|
| `c02` | Thêm `MIN_SCORES` |
| `c08` | Cảnh báo nếu không sửa đúng 4 nhãn |
| `c13` | Từ chối train tiếp khi thiết lập hoặc dữ liệu khác lần đã lưu |
| `c20` | Ghi điểm tối thiểu vào `labels.txt` |

#### Bản v3a khác bản v2 thế nào

Vẫn 12 loại biển, cùng model YOLOv5n và cỡ ảnh 416. Bản v3b giữ mọi thay đổi trong bảng này.

| Phần | Bản v2 | Bản v3a | Vì sao |
|---|---|---|---|
| Chia ảnh | Theo cách chia có sẵn, `test` gộp vào train | Chia lại theo khối clip liền số, `test` để riêng | Ảnh của một clip, và của các clip quay cùng một chỗ, có cùng một tấm biển. Nếu biển đó có ở cả train và test thì số đo cao giả |
| Chọn `best.pt` | 666 ảnh thật và 1.200 ảnh tạo thêm | Chỉ ảnh thật (`val`, `val_view`) | Ảnh tạo thêm dễ hơn thực tế |
| Khung hình | Cả hình | Có thêm ảnh cắt 4:3 như vùng nhìn của app | Trên board, model chỉ thấy 1/3 chiều rộng hình |
| Cỡ biển dán | 75% rộng 12 đến 36 px | 20% rộng 16 đến 28, 55% rộng 28 đến 48, 25% rộng 48 đến 90 px | App bỏ qua biển dưới 28 px. Khi đo bằng video, v2 chỉ đúng 14 trong 30 biển cỡ 28 đến 36 px |
| Nhòe chuyển động | Không có | 35% ảnh dán thêm, 25% ảnh cắt để train | Trên board, v2 đúng 55 trong 132 lần ở 60 km/h, so với 76 trong 132 ở 30 km/h |
| Góc nhìn | Chỉ bóp ngang | Xoay nhẹ và phối cảnh | Biển bên đường được nhìn từ bên cạnh |
| Biển ngoài 12 loại | Không ghi nhãn | 3 nhãn `P.khac`, `W.khac`, `R.khac` | Để model có chỗ xếp biển lạ, thay vì gọi bằng tên một loại đã biết |
| `WEAK` (dán gấp đôi) | 4 loại | Thêm P.123a, P.103c, P.124a, P.131a | Các loại này kém nhất khi thử |
| P.123a, P.123b tự vẽ | Một kiểu mũi tên | Mỗi hình một kiểu hơi khác | Bộ ảnh chỉ có vài biển P.123a |
| Số vòng | 100, dừng sớm sau 25 | Nhiều nhất 150, dừng sớm sau 40 | Có nhiều loại ảnh khác nhau hơn |

#### Kết quả của bản v3a

Train ngày 30/12/2026, dừng sớm ở vòng 136, `best.pt` là vòng 96. Trên bộ `test_view`: P 0,93, R 0,84. Không so số này với v2, vì v2 có thể đã học một phần các ảnh đó.

So bằng 10 đoạn video cam hành trình (khoảng 43 phút, 183 biển thuộc 12 loại), cùng bộ lọc của app:

| | Bản v2 | Bản v3a |
|---|---|---|
| Đúng | 131 | 127 |
| Đúng, biển 28 đến 36 px | 14 trong 30 | 13 trong 30 |
| Gọi sai tên hoặc báo khi không có biển | 23 | 24 |

Bản v3a không tốt hơn, nên app vẫn dùng v2. Lỗi rõ nhất là gọi P.123a thành P.103c, 4 lần. Phần lớn P.123a để train là hình vẽ, còn P.103c toàn là ảnh thật. Model học được kiểu ảnh thay vì chiếc ô tô: khi thử với P.103c **vẽ có ô tô**, v3a gọi 34 trong 42 hình là P.123a.

Bộ `val` của v3a cũng có lỗi: 181 trong 534 ảnh (nhóm `image_...`) bị kéo sai tỉ lệ, biển tròn thành hình bầu dục dẹt. `val` và `val_view` dùng để chọn `best.pt` và để dừng sớm, nên vòng được chọn có thể chưa phải vòng tốt nhất. Chưa đo lỗi này làm v3a kém đi bao nhiêu.

#### Bản v3b khác bản v3a thế nào

Bản trong thư mục này là v3b.

| Phần | Bản v3a | Bản v3b | Vì sao |
|---|---|---|---|
| Ảnh méo kiểu khác | Có, gần hết nằm trong `val` | Bỏ nhóm `image_...` (181 ảnh) | Kéo theo tỉ lệ chung thì biển tròn thành bầu dục dẹt |
| Chia ảnh | Theo clip | Vẫn theo clip, nhưng chia lại sau khi bỏ nhóm trên | Vì vậy **không so số `test_view` của v3b với v3a** |
| P.123a để train | 9 biển thật, còn lại là hình vẽ | Thêm 50 biển, từ 43 ảnh P.103c thật đã xoá ô tô | Hai ảnh giống hệt nhau trừ chiếc ô tô, nên model phải nhìn vào ô tô |
| Hình vẽ | P.123a, P.123b | Thêm P.103c | Để hình vẽ không còn là dấu hiệu của P.123a |
| P.103c khi dán | Như loại khác | Rộng từ 24 px, không bị che | Không thấy ô tô thì không khác gì P.123a |
| Vật không phải biển | Cờ đỏ, đuôi xe | Thêm logo tròn, số trên quảng cáo, mặt sau biển, đèn giao thông, mũ bảo hiểm | Đây là những thứ v2 và v3a báo nhầm trong video |

Phần `val` có 10 và `test` có 4 biển P.123a, đều là ảnh P.103c đã xoá ô tô. Số đo của P.123a vì vậy chỉ để tham khảo, cần thử thêm bằng video. P.103c không bị che ngay cả trong bộ `hide`, nên số `hide` của loại này không cho biết khả năng nhận biển bị che. Phần `val` không có P.123b.

#### Kết quả của bản v3b

Train ngày 31/12/2026 trên Kaggle, dừng sớm ở vòng 138, `best.pt` là vòng 98. Trên bộ `test_view`: P 0,94, R 0,85. Yếu nhất là P.124a (R 0,61) và W.245a (R 0,73).

So bằng 10 đoạn video như bản v3a, nhưng theo cách khác. Model chạy trên mọi vùng nhìn, rồi bộ lọc của app được mô phỏng ở 25 khung hình mỗi giây. Vì vậy số của v2 ở đây hơi khác bảng của v3a. "Báo sai" gồm gọi sai tên và báo khi không có biển, mọi lần đều đã xem ảnh.

| | Bản v2 | Bản v3b |
|---|---|---|
| 2 vùng nhìn, đúng | 128 | 127 |
| 2 vùng nhìn, báo sai | 15 | 16 |
| 4 vùng nhìn, đúng | 158 | 157 đến 158 |
| 4 vùng nhìn, báo sai | 14 đến 20 | 23 đến 24 |

Khoảng "đến" là do kết quả đổi theo vùng nhìn được xem đầu tiên.

Bản v3b không tốt hơn, nên app vẫn dùng v2. v3b không còn gọi P.123a thành P.103c, nhưng có lỗi mới là gọi P.124c (cấm rẽ trái và quay đầu) thành P.123a. Hai lỗi khác v2 cũng có, nhưng v3b mắc nhiều hơn: gọi P.117 (giới hạn chiều cao, "3,7 m") thành P.127, và báo logo tròn trên phố thành P.127 hoặc P.130.

Lúc phát đoạn `halong_haiphong` cho v3b, trình duyệt bỏ 750 khung hình, với v2 là 87. So sánh ở đoạn này có thể hơi thiệt cho v3b.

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
| `group_of`, `label_of`, `add_others` | Gộp biển ngoài `KEEP` vào 3 nhãn "khác" theo hình dáng | Biển vuông không nhầm với 12 loại, nên không ghi nhãn. R.122 "Dừng lại" màu đỏ, nên xếp vào `P.khac` |
| `video_of`, `group_videos` | Đọc tên clip từ tên file, ví dụ `IMG_4004-MOV_out0038_png` là khung 38 của clip `IMG_4004` | Clip có quá 8% số ảnh được cắt ở chỗ số khung nhảy xa nhất |
| `clip_of`, `blocks_of` | Đọc số của clip, rồi gom khoảng 5 clip liền số thành một khối | Nhiều clip liền số quay cùng một chỗ, ví dụ `IMG_4004`, `4005`, `4006` |
| `split_videos` | Giao cả khối cho `train`, `val` hoặc `test`. Clip cách một clip của phần khác không quá 3 số (`GUARD`) thì bị bỏ ra | Thử nhiều cách, chọn cách mà loại biển nào cũng gần đúng tỉ lệ 70/15/15 và ít phải bỏ ảnh. Hai clip cùng chỗ mà cách nhau trên 3 số thì vẫn có thể lọt |
| `drop_twins` | Bỏ ảnh train là bản sao của ảnh `val` hoặc `test` | Chỉ bắt được cùng một ảnh lưu nhiều lần, không bắt được hai ảnh chụp cùng một chỗ |
| `round_sign_aspect` | Đo tỉ lệ rộng/cao của biển tròn | Kết quả 0,56 cho thấy ảnh 16:9 đã bị ép thành hình vuông |
| `drop_odd_shapes` | Bỏ clip có biển tròn méo khác tỉ lệ chung quá 1,8 lần | Nhóm `image_...` có tỉ lệ khoảng 1,6, một phần gần 1,0. Kéo theo 0,56 thì biển bị dẹt |
| `rub_out_car`, `add_twins` | Xoá ô tô trên ảnh P.103c rồi ghi nhãn P.123a, ảnh mới nằm cùng phần với ảnh gốc | Có thêm P.123a từ ảnh thật. Biển bị che hoặc quá mờ thì bỏ qua |
| `copy_image` | Kéo ảnh về tỉ lệ đúng | Camera trên board nhìn biển tròn là tròn, ảnh train cũng phải vậy |
| `build` | Ghi bộ ảnh mới vào `/content/signs` | Đánh số lại loại biển từ 0, thêm tối đa 40% ảnh không có biển cần nhận để model bớt báo nhầm |

Ô `c11` in bảng số biển thật của từng loại trong ba phần, và ghi `split.csv` cho biết ảnh nào thuộc clip nào và phần nào (`bo` là bị bỏ ra). File này có trong zip kết quả.

### Mục 5, ô `hard0` và `hard1`: tạo thêm ảnh

Ô này tạo hai kiểu ảnh, đều là 416 × 312 như phần hình app đưa vào model.

**Ảnh thật cắt theo vùng nhìn của app** (`view`, `val_view`, `test_view`, hàm `make_views`): chọn một biển thật, cắt vùng 4:3 quanh nó sao cho biển rộng khoảng 28 đến 90 px, rồi phóng về 416 × 312. Vùng cắt không nhỏ hơn 200 px của ảnh gốc, vì nhỏ hơn thì ảnh quá mờ. Do đó biển rất nhỏ trong ảnh gốc vẫn có thể dưới 28 px. Ảnh train có biển trong `WEAK` được cắt hai lần, ở hai vị trí khác nhau.

**Ảnh dán thêm biển** (`hard` và bốn bộ đo, hàm `make_hard`), mỗi ảnh được tạo như sau:

1. Chọn ngẫu nhiên một ảnh đường thật, cắt một vùng 4:3 làm nền (`window`, `cut_view`).
2. Khoảng 25% số ảnh được làm tối và ngả vàng để giống ban đêm (`darken`).
3. Chọn 1 đến 3 biển thuộc 12 loại, và 0 đến 2 biển loại khác, đã cắt từ ảnh thật. Biển phải rõ, không bị ảnh cắt mất và không chồng biển khác.
4. Chọn cỡ theo bảng `SIZES`, rồi chọn biển đủ nét cho cỡ đó. Biển không bị phóng quá 2 lần (`pick`).
5. Xoay tối đa 6 độ. 40% bị nghiêng để giống nhìn từ bên cạnh, một bên thấp hơn bên kia, rồi phóng lại cho cạnh dài đúng cỡ đã chọn (`tilt`).
6. Khoảng 40% bị che từ 20 đến 40% diện tích, mép che không đều như lá cây hoặc xe (`cover`).
7. Dán theo đúng hình của biển, tròn hoặc tam giác, để không dính nền cũ (`sign_mask`, `paste`).
8. 35% số ảnh bị nhòe cả hình, chủ yếu theo chiều ngang, dài từ 5 đến 35% bề rộng của biển nhỏ nhất vừa dán (`shake`). Vệt nhòe nằm cân hai bên, nên khung nhãn vẫn đúng.
9. Thêm nhiễu cho ảnh tối và khoảng 30% ảnh ngày (`grain`), rồi ghi nhãn.

Biển vuông và 0 đến 2 vật vẽ thêm mỗi ảnh (`decoy`, `draw_decoy`) **không ghi nhãn**, để model học rằng đó không phải biển cần nhận. `DECOYS` ghi loại vật và mức hay gặp. Bộ ảnh có ít P.123a, P.123b và P.103c, nên code vẽ thêm ba loại này (`draw_turn`).

Hai điểm giữ cho việc đo đúng:
- Biển và nền của các bộ đo chỉ lấy từ phần `test`, không lấy từ phần train.
- Số ngẫu nhiên được cố định (`seed`), nên chạy lại với cùng dữ liệu và thiết lập sẽ ra cùng nhãn. Nhờ đó mới train tiếp được trên máy Colab khác.

### Mục 6, ô `c13`: train

Ô này làm bốn việc:

1. **Sửa thiết lập train:** đổi `fliplr` từ 0,5 thành 0.
2. **Lấy lại lần train dở** nếu có (`restore`), rồi kiểm tra có đúng thiết lập và dữ liệu không (`check_settings`).
3. **Tự lưu:** một luồng chạy nền chép file mới sang `SAVE_DIR`, 20 giây kiểm tra một lần (`keep_saving`). File được chép sang tên tạm rồi mới đổi tên, để không bị hỏng nếu Colab ngắt giữa lúc chép.
4. **Gọi `train.py`:**

```bash
python train.py --weights yolov5n.pt --data /content/signs/data.yaml --hyp /content/hyp_signs.yaml \
  --img 416 --batch 64 --epochs 150 --patience 40 --noautoanchor --workers 2 \
  --project /content/runs --name signs --exist-ok --cache ram
```

| Tham số | Ý nghĩa |
|---|---|
| `--weights yolov5n.pt` | Bắt đầu từ model đã biết nhận vật thể nói chung |
| `--data` | Danh sách thư mục ảnh và tên loại biển |
| `--img 416` | Cỡ ảnh đưa vào model, bằng cỡ dùng trên board |
| `--batch 64` | Số ảnh học cùng lúc. Giảm nếu GPU hết bộ nhớ |
| `--epochs 150` | Số lần nhiều nhất học qua toàn bộ ảnh |
| `--patience 40` | Dừng sớm nếu 40 vòng liền không tốt hơn |
| `--noautoanchor` | Giữ bộ khung mẫu mặc định, vì app dùng đúng bộ đó |
| `--cache ram` | Giữ ảnh trong RAM. Lần trước mỗi vòng giảm từ khoảng 2,5 phút còn khoảng 0,9 phút |

Trong một vòng, YOLOv5 trộn ngẫu nhiên các ảnh, dự đoán, so với nhãn để tính ba sai số (vị trí khung, có biển hay không, loại biển), rồi chỉnh trọng số. Hết vòng, nó đo trên ảnh thật của phần `val` (`val` và `val_view`) và ghi một dòng vào `results.csv`. Việc chọn `best.pt` và dừng sớm dựa trên số đo này. Phần `test` không được dùng ở đây.

### Mục 7, ô `c15`: đo độ chính xác

Gọi `val.py` cho hai cỡ ảnh và sáu bộ đo (`test`, `test_view`, `far`, `hide`, `night`, `blur`), tất cả 12 lần. Kết quả in ra màn hình, một dòng cho mỗi loại biển:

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
| 1 | Biển nhỏ, mỗi ô rộng 8 px | 60 × 52 × 52 |
| 2 | Biển vừa, mỗi ô rộng 16 px | 60 × 26 × 26 |
| 3 | Biển lớn, mỗi ô rộng 32 px | 60 × 13 × 13 |

Số 60 = 3 khung mẫu × (4 số vị trí + 1 điểm có biển + 15 nhãn). Model v2 có 12 loại nên số này là 51. Thêm một loại biển thì số này tăng 3.

`export.py` cũng ghi kích thước 9 khung mẫu ra `RK_anchors.txt`. Notebook dừng nếu chúng khác bộ mặc định, vì app sẽ tính sai vị trí biển.

### 4.3. Từ ONNX sang RKNN (ô `c17`, `c18`)

NPU của RV1103 tính bằng số nguyên 8 bit, nên phải đổi các số thực sang khoảng từ -128 đến 127:

1. Notebook lấy ngẫu nhiên 150 ảnh từ `view` và `hard`, thu về 416 × 416 và thêm viền xám (114, 114, 114), giống cách app chuẩn bị ảnh.
2. `to_rknn.py` cho các ảnh này chạy qua model để biết mỗi lớp có giá trị trong khoảng nào, rồi chọn cách đổi số.
3. Phép chia 255 được đưa vào trong model (`mean_values`, `std_values`), nên app đưa thẳng ảnh RGB từ 0 đến 255.

File giảm từ 7,1 MB còn 2,0 MB.

### 4.4. Đóng gói (ô `c20`)

`traffic_sign_model.zip` gồm:

| Trong zip | Dùng để |
|---|---|
| `signs_416.rknn`, `signs_320.rknn` | Chạy trên board. App dùng cỡ 416 |
| `signs_416.onnx`, `signs_320.onnx` | Chạy thử trên PC |
| `labels.txt` | Tên 12 loại và 3 nhãn "khác", đúng thứ tự, kèm điểm tối thiểu nếu có |
| `best.pt`, `results.csv`, hai biểu đồ | Lưu lại, dùng cho lần sau |
| `test/` | Vài ảnh PPM để thử trên board |
| `sets/` | Sáu bộ ảnh đo có nhãn, để so các model |
| `split.csv` | Mỗi ảnh gốc thuộc clip nào, phần nào |

Ví dụ một dòng `labels.txt` có điểm tối thiểu (giữa tên và số là phím Tab):

```text
R.302a Hướng phải đi vòng chướng ngại vật	0.8
```

Ba nhãn "khác" có điểm tối thiểu là 1, nghĩa là app không bao giờ báo:

```text
P.khac Biển cấm khác	1
```

### 4.5. App trên board dùng model thế nào

Code nằm ở [main.cpp](../project/app/traffic_sign/src/main.cpp) và [yolo_decode.cpp](../project/app/traffic_sign/src/yolo_decode.cpp).

1. **Lấy hình:** camera cho hình 1440 × 1080. App lần lượt xem hai vùng ở hai bên đường, mỗi vùng bằng 1/3 chiều rộng và 1/3 chiều cao.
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
   - Bỏ kết quả dưới điểm tối thiểu riêng của loại, và mọi kết quả của loại có điểm tối thiểu là 1 (`drop_weak`). Bước này nằm sau `nms`, nên nhãn "khác" vẫn tranh chỗ với 12 loại: biển lạ được nhận là "khác" thì không bị gọi bằng tên một loại đã biết.
6. **Lọc theo thời gian** (`SignFilter`): biển phải xuất hiện ít nhất 3 lần trong 5 hình gần nhất. Biển đã báo thì không báo lại cho đến khi vắng mặt 10 hình.
7. **In kết quả:** `sign <mã và tên> score=<điểm> box=<vị trí trong hình camera>`.

App tự đếm số loại từ model và so với `labels.txt`. Nếu hai số khác nhau, app báo lỗi và dừng. Nếu cùng số lượng nhưng sai thứ tự thì app **không biết được**, và sẽ gọi sai tên biển. Vì vậy luôn chép hai file của cùng một lần train.

## 5. Train từ đầu

"Từ đầu" có hai nghĩa, dự án dùng cách A.

### A. Lần train mới, bắt đầu từ `yolov5n.pt` (nên dùng)

1. Làm theo các bước trong [README.md](README.md#các-bước-train).
2. Đặt `SAVE_DIR` là một thư mục mới hoặc trống, để `RESUME_ZIP` trống. Nếu máy Colab đó vừa train xong một lần, xóa thêm `/content/runs/signs`, nếu không mục 6 sẽ bỏ qua bước train.
3. Chạy mọi mục từ trên xuống. Mục 6 bắt đầu từ vòng 0.

`yolov5n.pt` đã biết nhận cạnh, màu và hình khối từ bộ ảnh COCO. Lần trước, 343 trong 349 nhóm trọng số được dùng lại. Sáu nhóm còn lại là lớp cuối, phải học mới vì số loại khác nhau (80 loại của COCO và 12 loại biển của bản v2).

### B. Từ trọng số ngẫu nhiên

Ở mục 6, đổi `--weights yolov5n.pt` thành `--weights '' --cfg models/yolov5n.yaml`. Model chưa biết gì, nên cần nhiều ảnh và nhiều vòng hơn hẳn. Với vài nghìn ảnh, kết quả thường kém hơn cách A. Dự án **chưa chạy thử** cách này và không khuyên dùng.

## 6. Train lần tiếp theo

Chọn theo tình huống:

| Tình huống | Cách làm |
|---|---|
| Lần train bị ngắt giữa chừng | 6.1 Chạy tiếp |
| Đã train xong, muốn train thêm vòng | 6.2 Lần train mới từ `best.pt` |
| Có thêm ảnh, giữ nguyên các loại biển | 6.2 hoặc 5A, rồi so sánh |
| Thêm, bớt hoặc đổi thứ tự loại biển | 5A |
| Từ bản v2 hoặc v3a sang bản v3b | 5A |

### 6.1. Chạy tiếp lần bị ngắt

Cần `last.pt` của lần **chưa xong**. Model, bộ tối ưu và số vòng đều được nạp lại.

- **Có `SAVE_DIR`:** mở lại notebook, giữ nguyên mọi thiết lập, chạy lại từ đầu. Mục 6 tự lấy file từ `SAVE_DIR` và chạy `train.py --resume`.
- **Chỉ có file zip:** ghi đường dẫn vào `RESUME_ZIP`. Trong zip phải có `runs/signs/weights/last.pt`, `runs/signs/opt.yaml`, và một trong hai file `runs/signs/settings.json` hoặc `signs/labels.txt`. Thiếu cả hai thì notebook dừng, vì không biết lần train đó dùng những loại biển nào.

Vẫn phải chạy lại mục 2 đến 5, vì máy Colab mới không còn ảnh. Kiểm tra dòng `Resuming training from ... from epoch N to 150 total epochs`: N phải là vòng đã lưu, không phải 0.

Model hiện tại được train theo cách này: dừng sau 28 vòng, rồi chạy tiếp từ file zip cho đến vòng 100.

### 6.2. Lần train mới từ `best.pt`

**Không dùng `best.pt` của bản v2 cho notebook này.** Bản v2 chỉ có 12 loại, và có thể đã học những ảnh nay nằm trong phần `test`, nên số đo sẽ cao giả. Chỉ dùng `best.pt` được train bằng chính cách chia ảnh này.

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
   ffmpeg -rtsp_transport tcp -i rtsp://127.0.0.1:5554/live/0 -vf fps=1 duong_a-%04d.jpg
   ```

2. **Gắn nhãn** bằng công cụ xuất được định dạng YOLOv5, ví dụ Roboflow. Khoanh sát mép biển, và khoanh **mọi** biển có trong ảnh, cả loại ngoài 12 loại, với đúng mã của nó. Notebook tự gộp chúng vào nhãn "khác". Biển bị bỏ sót sẽ dạy model rằng đó không phải biển.
3. **Khớp số loại:** số trong file nhãn phải theo `data.yaml` của bộ ảnh Roboflow (59 loại), không phải theo `labels.txt` (15 nhãn).
4. **Khớp tỉ lệ:** notebook coi mọi ảnh đều bị ép như bộ gốc, và bỏ clip có biển tròn méo khác hẳn. Vì vậy phải kéo chiều cao của ảnh mới lên 16/9 lần trước khi thêm vào. Nhãn giữ nguyên:

   ```python
   from PIL import Image
   im = Image.open("anh.jpg")
   im.resize((im.width, round(im.height * 16 / 9))).save("anh_moi.jpg", quality=95)
   ```

5. **Thêm vào bộ ảnh:** giải nén bộ ảnh đã tải, chép ảnh vào `train/images`, nhãn vào `train/labels`. Notebook tự chia ảnh theo tên file, nên đặt tên dạng `<tên chuyến>-<số>.jpg`, mỗi chuyến đi một tên bằng chữ, ví dụ `duong_a-0001.jpg`. Các ảnh chụp cùng một chỗ phải có cùng tên chuyến, nếu không kết quả đo sẽ cao giả.
6. **Nén lại**, đưa lên Colab và ghi đường dẫn vào `ZIP_PATH`.

### 6.4. So sánh trước khi thay model cũ

1. Đo cả hai model trên **cùng một** bộ ảnh `test_view`. Riêng model v2 có thể đã học một phần các ảnh này, nên để so v2 với v3a hoặc v3b thì dùng video và bài thử trên board. Số trong `results.csv` của hai lần train với dữ liệu khác nhau thì không so được.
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
