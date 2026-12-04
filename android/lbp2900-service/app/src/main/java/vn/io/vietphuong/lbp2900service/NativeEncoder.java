// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.lbp2900service;
import android.graphics.Bitmap;
final class NativeEncoder {
 static { System.loadLibrary("lbp2900_android"); }
 static native long begin(String path,int paper,long jobHigh,long jobLow);
 static native int page(long handle,Bitmap bitmap);
 static native int end(long handle,boolean success);
}
