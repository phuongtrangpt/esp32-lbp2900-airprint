// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.lbp2900service;

import java.io.*;
import java.net.*;
import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.zip.CRC32;

final class Transport {
    static final long MAX = 256L * 1024 * 1024;
    private static final int HEADER_SIZE = 40;
    private static final int MAX_PAYLOAD = 87000;
    private static final int ACK = 7, ERROR = 8, END_JOB = 5;

    interface Progress { void update(long done, long total, String message); }

    static final class Cancel {
        final AtomicBoolean flag = new AtomicBoolean();
        volatile Closeable connection;

        void check() throws InterruptedIOException {
            if (flag.get()) throw new InterruptedIOException("Đã hủy. Một số trang có thể đã in.");
        }

        synchronized void attach(Closeable stream) throws IOException {
            connection = stream;
            if (flag.get()) {
                stream.close();
                check();
            }
        }

        synchronized void cancel() {
            flag.set(true);
            if (connection != null) {
                try { connection.close(); } catch (IOException ignored) {}
            }
        }
    }

    private static boolean matches(byte[] request, byte[] response) {
        for (int i = 8; i < 32; i++) if (request[i] != response[i]) return false;
        return true;
    }

    private static int payloadSize(byte[] header) throws IOException {
        ByteBuffer fields = ByteBuffer.wrap(header);
        if (fields.getInt(0) != 0x4c425053 || fields.get(4) != 1 || fields.getShort(6) != 0)
            throw new IOException("Sai giao thức LBP2900 Service");
        int size = fields.getInt(32);
        if (size < 0 || size > MAX_PAYLOAD) throw new IOException("Khối in vượt giới hạn");
        return size;
    }

    private static void verify(byte[] header, byte[] payload, int size) throws IOException {
        CRC32 crc = new CRC32();
        crc.update(payload, 0, size);
        if ((int)crc.getValue() != ByteBuffer.wrap(header).getInt(36))
            throw new IOException("Sai mã kiểm tra dữ liệu in");
    }

    static void send(String host, int port, File path, Cancel cancel, Progress progress) throws IOException {
        long total = path.length();
        if (total < HEADER_SIZE || total > MAX) throw new IOException("Tệp in vượt giới hạn");
        byte[] header = new byte[HEADER_SIZE], response = new byte[HEADER_SIZE];
        byte[] payload = new byte[MAX_PAYLOAD], error = new byte[1];
        long sent = 0;
        try (Socket socket = new Socket();
             DataInputStream spool = new DataInputStream(new BufferedInputStream(new FileInputStream(path)))) {
            cancel.attach(socket);
            socket.connect(new InetSocketAddress(host, port), 5000);
            socket.setSoTimeout(135000);
            socket.setTcpNoDelay(true);
            DataInputStream in = new DataInputStream(new BufferedInputStream(socket.getInputStream()));
            OutputStream out = new BufferedOutputStream(socket.getOutputStream());
            while (sent < total) {
                cancel.check();
                spool.readFully(header);
                int size = payloadSize(header);
                spool.readFully(payload, 0, size);
                verify(header, payload, size);
                out.write(header);
                out.write(payload, 0, size);
                out.flush();
                sent += HEADER_SIZE + size;

                in.readFully(response);
                int responseSize = payloadSize(response);
                if (!matches(header, response))
                    throw new IOException("Phản hồi ESP không khớp lệnh in");
                if (response[5] == ERROR && responseSize == 1) {
                    in.readFully(error);
                    verify(response, error, 1);
                    throw new IOException("ESP từ chối lệnh in · mã " + error[0]);
                }
                if (response[5] != ACK || responseSize != 0)
                    throw new IOException("ESP chưa xác nhận khối in");
                verify(response, error, 0);
                progress.update(sent, total, "Đang chuyển dữ liệu CAPT");
                if (header[5] == END_JOB && sent == total) return;
            }
            throw new IOException("Tệp in thiếu dấu kết thúc");
        } catch (IOException failure) {
            if (sent > 0 && !cancel.flag.get())
                throw new IOException(failure.getMessage() + ". Kiểm tra giấy trước khi gửi lại.", failure);
            throw failure;
        } finally {
            cancel.connection = null;
        }
    }
}
