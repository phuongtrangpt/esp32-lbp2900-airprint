# HP P1006 Print Connect LAN + Wi-Fi beta

Firmware `1.0.4-connect-lan-beta2` for ESP32-S3 N16R8 and W5500 HW-243.
Build with `pio run -e hp_pc_lan`. The branch workflow produces USB flash parts,
a web installer manifest and an OTA manifest for profile `hp_pc_lan`.

| W5500 | ESP32-S3 |
| --- | --- |
| VCC | 3.3 V |
| GND | GND |
| SCLK | GPIO 12 |
| MOSI | GPIO 11 |
| MISO | GPIO 13 |
| CS/SCS | GPIO 10 |
| INT | GPIO 9 |
| RST | GPIO 8 |

Keep the printer on ESP32-S3 USB OTG (GPIO 19/20). Ethernet uses DHCP and has
priority for the default route. Wi-Fi stays connected when configured. The
`/network` page shows both addresses. Its IP settings apply to Wi-Fi.

1. Flash the beta over UART using the USB manifest. The beta has a separate app
   identity from the stable firmware. Keep the stable USB package available to
   return to that version.
2. With the printer on, plug in Ethernet and find its DHCP address in the
   router or in the serial log (`Ethernet DHCP IP`). Open the web UI at that IP.
3. Enter that IP in Print Connect on Windows and Android, then print one page
   from each. Repeat using the ESP's Wi-Fi IP. Both use the existing TCP 9101
   protocol. For standard IPP use `ipp://<ip>:631/ipp/print`.
4. With both interfaces connected, check AirPrint discovery and send jobs over
   each interface. Unplug Ethernet during a transfer and verify the ESP stays
   responsive at the Wi-Fi IP. Set the Wi-Fi IP in clients configured with the
   Ethernet IP before beginning another job. Verify paper output before
   resending a job that lost its connection during transfer.
5. Reconnect Ethernet, verify DHCP and print again. Confirm an OTA manifest
   for the stable profile is rejected by the beta. The beta OTA artifacts use
   a separate `firmware/hp_pc_lan/` path and require separate hosting.

Physical printer, network switching and OTA verification require the test board.

## In hai mặt thủ công trên trang web

Mở tài liệu, chọn **Trang lẻ** và in một bản. Chờ giấy ra hết rồi nạp lại
xấp giấy đã lật. Mở lại cùng tài liệu, dùng cùng khổ giấy, chiều giấy và phạm
vi, chọn **Trang chẵn** rồi in. Bật **Đảo thứ tự trang** nếu cách xếp xấp
giấy cần in từ trang lớn xuống trang nhỏ. Thử trước với tài liệu bốn trang
để xác định cách lật và thứ tự trên khay HP P1006. Nếu số trang lẻ, để riêng
tờ cuối cần để trống mặt sau trước lượt in trang chẵn.
