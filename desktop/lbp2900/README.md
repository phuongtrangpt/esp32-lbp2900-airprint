# Canon LBP2900 Service Alpha trên Windows

Gói Alpha cài dịch vụ nền tự khởi động và máy in **Canon LBP2900 Service - Viet Phuong**. Windows tạo raster từ ứng dụng in. Dịch vụ dùng HiSCoA để mã hóa dữ liệu trang rồi gửi cho ESP32 qua LAN. Gói này cần firmware LBP2900 Service Alpha và Windows có Microsoft IPP Class Driver.

1. Giải nén toàn bộ gói vào một thư mục.
2. Mở PowerShell bằng quyền quản trị tại thư mục đó. Chạy `.\setup.ps1 -EspIp 192.168.1.50` và thay IP ví dụ bằng IP của ESP. Khi chưa lưu IP, dịch vụ thử tìm thiết bị qua tên `canon-lbp2900-service.local`.
3. Mở tài liệu và chọn máy in **Canon LBP2900 Service - Viet Phuong**.

Chạy lại bộ cài để cập nhật. Nếu bỏ tham số `-EspIp`, dịch vụ dùng địa chỉ đã lưu. Gỡ dịch vụ và hàng đợi bằng `.\setup.ps1 -Remove`. Gỡ cài đặt giữ địa chỉ ESP cho lần cài lại.

Để quay về firmware LBP2900 hiện tại, dùng nạp USB trên trang nạp chính thức và chọn đúng mẫu LBP2900. Cấu hình Wi‑Fi có thể cần thiết lập lại nếu chọn xóa flash toàn bộ.

Bản thử hỗ trợ A4, Letter, A5 và A6, một mặt, tối đa 99 bản qua IPP. Khi kết nối gián đoạn, kiểm tra các trang giấy đã ra trước khi gửi lại. Trạng thái dịch vụ và nhật ký ngắn nằm tại `%ProgramData%\VietPhuong\LBP2900-Service\status.json`.
