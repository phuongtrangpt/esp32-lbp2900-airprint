# HP LaserJet P100x USB TEST1

Bản 0.1.0-hp-p100x-test1 dành cho ESP32-S3 N16R8, in qua AirPrint/IPP và nút in thử. Dùng bo riêng để thử nếu đang dùng P1006 ổn định.

| Máy in | USB VID:PID | File ESP tự nạp |
| --- | --- | --- |
| HP LaserJet P1005 | 03f0:3d17 | sihpP1005.dl |
| HP LaserJet P1006 | 03f0:3e17 | sihpP1006.dl |
| HP LaserJet P1007 | 03f0:4817 | sihpP1005.dl |
| HP LaserJet P1008 | 03f0:4917 | sihpP1006.dl |

1. Giải nén ZIP. Dùng cổng USB serial để nối ESP32 với Windows và mở PowerShell trong thư mục vừa giải nén.
2. Chạy `py -m pip install esptool==4.9.0`, sau đó chạy `py .\flash.py --port COM31 --build-dir .`. Thay COM31 bằng cổng thực tế.
3. Cắm máy in vào cổng USB OTG của ESP, bật máy in. Nếu ESP chưa có Wi-Fi, kết nối hotspot cài đặt của ESP và mở `http://192.168.4.1`.
4. Bấm BOOT một lần để in trang thử, hoặc chọn HP LaserJet P100x ESP 32 trong danh sách máy in trên điện thoại. In lệnh đầu tiên có thể chờ thêm khoảng 6 giây để máy in khởi động.

ESP kiểm tra FWVER qua USB trước khi in. Khi máy in chưa có firmware, ESP gửi file nhúng sẵn theo mã USB rồi kiểm tra FWVER lại. Phần nạp máy in hoạt động ngay cả khi mạng không có Internet.

Nếu gặp lỗi, ghi lại model, phiên bản và log serial 115200 từ lúc bật máy in đến lúc in thử. Khi báo lỗi, gửi kèm dòng `sending sihpP100*.dl` và kết quả `FWVER`. Bản thử chưa xác nhận trên máy in thật.

Kênh OTA của bản này dùng đường dẫn riêng `https://esp.vietphuong.io.vn/firmware/hp_p100x/ota-manifest.json`. Bản TEST1 được cài qua USB.
