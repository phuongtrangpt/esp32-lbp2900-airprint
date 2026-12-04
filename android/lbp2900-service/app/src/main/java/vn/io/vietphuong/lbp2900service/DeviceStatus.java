// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.lbp2900service;

import java.io.*;
import java.net.*;
import org.json.JSONObject;

final class DeviceStatus {
    final int code;
    final String text;

    DeviceStatus(int code, String text) {
        this.code = code;
        this.text = text;
    }

    static DeviceStatus probe(String host) {
        if (host.isEmpty()) return new DeviceStatus(2, "Chưa nhập IP của ESP");
        HttpURLConnection connection = null;
        try {
            connection = (HttpURLConnection) new URL("http://" + host + "/api/lbp2900-service").openConnection();
            connection.setConnectTimeout(2000);
            connection.setReadTimeout(2000);
            connection.setInstanceFollowRedirects(false);
            if (connection.getResponseCode() != 200)
                return new DeviceStatus(2, "ESP chưa chạy firmware LBP2900 Service Alpha");
            ByteArrayOutputStream body = new ByteArrayOutputStream();
            try (InputStream input = connection.getInputStream()) {
                byte[] block = new byte[1024];
                for (int count; (count = input.read(block)) != -1;) {
                    if (body.size() + count > 8192) throw new IOException("Phản hồi quá lớn");
                    body.write(block, 0, count);
                }
            }
            JSONObject reply = new JSONObject(body.toString("UTF-8"));
            if (reply.optInt("protocol") != 1 || !reply.optBoolean("printer_connected"))
                return new DeviceStatus(2, "ESP chưa nhận Canon LBP2900 qua USB");
            return reply.optBoolean("busy")
                ? new DeviceStatus(1, "Máy in đang bận")
                : new DeviceStatus(0, "Canon LBP2900 đã sẵn sàng");
        } catch (Exception error) {
            return new DeviceStatus(2, "Kiểm tra Wi-Fi, nguồn ESP và địa chỉ IP");
        } finally {
            if (connection != null) connection.disconnect();
        }
    }
}
