# Canon LBP2900 0.9.8 Original

ESP32-S3 N16R8. Gói khôi phục dùng để thử nghiệm cộng đồng qua USB.

- Commit ghi trong source-code.tar.gz `86e17b4e83b482a6bbc777a97957e2e6e7ceb9f0`
- Firmware `0.9.8-vietphuong`, profile `vietphuong_canon`
- Ngày giờ build `Nov 21 2026 17:29:20`, ESP-IDF `5.5.0`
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

SHA-256 ZIP nguồn `fc00a4084c2cbb9d0c632e125e0c20b06d6ebc229f6814f2c142dd699e7c94d7`.
