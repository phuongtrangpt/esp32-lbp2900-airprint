# Canon LBP2900 0.9.10 Original

ESP32-S3 N16R8. Gói khôi phục dùng để thử nghiệm cộng đồng qua USB.

- Commit ghi trong source-code.tar.gz `0e8f0fb9170f5530bee781f4dfbb721f3a2859f4`
- Firmware `0.9.10-vietphuong`, profile `vietphuong_canon`
- Ngày giờ build `Nov 22 2026 13:32:30`, ESP-IDF `5.5.0`
- system.bin tại 0x0 chứa bootloader và partition table tại 0x8000
- ota_data_initial.bin tại 0xf000
- firmware.bin tại 0x20000
- firmware-merged.bin là tùy chọn nạp một file tại 0x0

Sao lưu cấu hình trước khi nạp. Xóa flash làm mất cấu hình Wi-Fi và chỉ cần
khi muốn thử trên flash sạch. Sau khi nạp, thiết lập lại Wi-Fi nếu cần.

```powershell
python -m esptool --chip esp32s3 --port COM15 write_flash 0x0 system.bin 0xf000 ota_data_initial.bin 0x20000 firmware.bin
```

Chọn cổng COM của ESP32. Khi cần thử sạch, sao lưu cấu hình trước rồi dùng
`python -m esptool --chip esp32s3 --port COM15 erase_flash`, sau đó nạp lại.
Gói lưu trữ có OTA manifest gốc để đối chiếu. Kênh thử nghiệm dùng USB.

SHA-256 ZIP nguồn `723321dbc294204d33ebda951bf744a5570c8dc447f15d54027545db6fea5e50`.

[GitHub Release gốc](https://github.com/phuongtrangpt/esp32-lbp2900-airprint/releases/tag/v0.9.10). ZIP khôi phục chỉ đóng gói lại profile Canon và mã nguồn đi kèm.
