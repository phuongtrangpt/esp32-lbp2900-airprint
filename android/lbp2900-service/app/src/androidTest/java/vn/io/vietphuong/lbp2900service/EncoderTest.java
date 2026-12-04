// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.lbp2900service;

import android.graphics.Bitmap;
import android.graphics.Color;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.*;
import java.util.zip.CRC32;

import static org.junit.Assert.*;

@RunWith(AndroidJUnit4.class)
public class EncoderTest {
    @Test public void encodesA6ToFramedCapt() throws IOException {
        File path = File.createTempFile("lbp2900-", ".lbps",
            InstrumentationRegistry.getInstrumentation().getTargetContext().getCacheDir());
        Bitmap bitmap = Bitmap.createBitmap(10500 * 300 / 2540, 14800 * 300 / 2540, Bitmap.Config.ARGB_8888);
        long handle = 0;
        try {
            bitmap.eraseColor(Color.WHITE);
            bitmap.setPixel(300, 300, Color.BLACK);
            handle = NativeEncoder.begin(path.getAbsolutePath(), 3, 1, 2);
            assertNotEquals(0L, handle);
            assertEquals(0, NativeEncoder.page(handle, bitmap));
            long complete = handle;
            handle = 0;
            assertEquals(0, NativeEncoder.end(complete, true));
            try (DataInputStream in = new DataInputStream(new FileInputStream(path))) {
                frame(in, 1, 0, 0);
                frame(in, 2, 1, 0);
                int bands = ((14800 - 800) * 600 / 2540 + 69) / 70;
                for (int block = 0; block < bands; block++) frame(in, 3, 1, block);
                frame(in, 4, 1, bands);
                frame(in, 5, 1, 0);
                assertEquals(-1, in.read());
            }
        } finally {
            if (handle != 0) NativeEncoder.end(handle, false);
            bitmap.recycle();
            path.delete();
        }
    }

    private static void frame(DataInputStream in, int kind, int page, int block) throws IOException {
        assertEquals(0x4c425053, in.readInt());
        assertEquals(1, in.readUnsignedByte());
        assertEquals(kind, in.readUnsignedByte());
        assertEquals(0, in.readUnsignedShort());
        assertEquals(1L, in.readLong());
        assertEquals(2L, in.readLong());
        assertEquals(page, in.readInt());
        assertEquals(block, in.readInt());
        int size = in.readInt();
        int checksum = in.readInt();
        assertTrue(size >= 0 && size <= 87000);
        byte[] body = new byte[size];
        in.readFully(body);
        CRC32 crc = new CRC32();
        crc.update(body);
        assertEquals(checksum, (int)crc.getValue());
    }
}
