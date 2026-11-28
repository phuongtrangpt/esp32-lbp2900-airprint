// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.printconnect;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import android.os.*;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;
import java.util.concurrent.*;

final class AppUpdater {
 final MainActivity activity;final TextView status;final Button check,install;final ProgressBar progress;
 final ExecutorService worker=Executors.newSingleThreadExecutor();final Handler main=new Handler(Looper.getMainLooper());
 volatile boolean closed,working;volatile HttpURLConnection connection;volatile InputStream reading;UpdateManifest latest;File ready;boolean awaitingPermission;
 AppUpdater(MainActivity a,android.widget.LinearLayout root){activity=a;
  android.widget.LinearLayout panel=a.card(root);panel.addView(a.text("Cập nhật ứng dụng",21,0xffffffff));
  status=a.text("Phiên bản "+BuildConfig.VERSION_NAME+" · Cập nhật giữ IP đã lưu",16,0xffc4d2e5);panel.addView(status);
  Switch automatic=new Switch(a);automatic.setText("Tự kiểm tra khi mở ứng dụng");automatic.setTextColor(0xffe6efff);automatic.setTextSize(16);automatic.setPadding(0,a.dp(12),0,a.dp(12));
  automatic.setChecked(a.getSharedPreferences("updates",0).getBoolean("automatic",true));panel.addView(automatic);automatic.setOnCheckedChangeListener((b,value)->a.getSharedPreferences("updates",0).edit().putBoolean("automatic",value).apply());
  progress=new ProgressBar(a,null,android.R.attr.progressBarStyleHorizontal);progress.setMax(100);progress.setVisibility(android.view.View.GONE);panel.addView(progress);
  check=a.button(panel,"Kiểm tra cập nhật",()->check());install=a.button(panel,"Tải và cài đặt",()->downloadOrInstall());install.setVisibility(android.view.View.GONE);
  panel.addView(a.text("Android sẽ yêu cầu xác nhận cài đặt. Không cần gỡ ứng dụng ở những lần cập nhật sau. Chỉ cập nhật khi không có lệnh in.",14,0xffa9bbd3));
  if(automatic.isChecked())main.post(this::check);
 }
 static String hex(byte[] bytes){StringBuilder s=new StringBuilder();for(byte b:bytes)s.append(String.format(Locale.ROOT,"%02x",b&255));return s.toString();}
 static int flags(){return Build.VERSION.SDK_INT>=28?PackageManager.GET_SIGNING_CERTIFICATES:PackageManager.GET_SIGNATURES;}
 static String certificate(PackageInfo info)throws Exception{android.content.pm.Signature[] signatures=Build.VERSION.SDK_INT>=28?(info.signingInfo==null?null:info.signingInfo.getApkContentsSigners()):info.signatures;if(signatures==null||signatures.length!=1)throw new SecurityException("Không xác nhận được chữ ký ứng dụng");return hex(MessageDigest.getInstance("SHA-256").digest(signatures[0].toByteArray()));}
 static long code(PackageInfo info){return Build.VERSION.SDK_INT>=28?info.getLongVersionCode():info.versionCode;}
 PackageInfo own()throws Exception{return activity.getPackageManager().getPackageInfo(activity.getPackageName(),flags());}
 boolean idle(){if(AppState.jobs.get()>0){status.setText("Đang in. Hãy chờ lệnh in xong trước khi cập nhật.");return false;}return true;}
 void ui(Runnable r){main.post(()->{if(!closed&&!activity.isDestroyed())r.run();});}
 void busy(boolean value){working=value;check.setEnabled(!value);install.setEnabled(!value);progress.setVisibility(value?android.view.View.VISIBLE:android.view.View.GONE);}
 HttpURLConnection open(URL url)throws Exception{if(!"https".equals(url.getProtocol())||!"esp.vietphuong.io.vn".equals(url.getHost())||(url.getPort()!=-1&&url.getPort()!=443)||url.getUserInfo()!=null)throw new SecurityException("Địa chỉ cập nhật không hợp lệ");HttpURLConnection c=(HttpURLConnection)url.openConnection();connection=c;c.setConnectTimeout(15000);c.setReadTimeout(30000);c.setUseCaches(false);c.setInstanceFollowRedirects(false);c.setRequestProperty("Cache-Control","no-cache");if(c.getResponseCode()!=200)throw new IOException("Máy chủ cập nhật trả HTTP "+c.getResponseCode());return c;}
 void check(){if(closed||working||!idle())return;latest=null;ready=null;install.setVisibility(android.view.View.GONE);busy(true);progress.setIndeterminate(true);status.setText("Đang kiểm tra phiên bản mới…");worker.execute(()->{
  try{HttpURLConnection c=open(new URL(UpdateManifest.ORIGIN+"/software/android-app-release.json"));byte[] data;try(InputStream in=c.getInputStream();ByteArrayOutputStream out=new ByteArrayOutputStream()){reading=in;byte[] b=new byte[4096];for(int n;(n=in.read(b))!=-1;){if(closed)return;if(out.size()+n>16384)throw new IOException("Thông tin cập nhật quá lớn");out.write(b,0,n);}data=out.toByteArray();}finally{reading=null;c.disconnect();}
   UpdateManifest m=new UpdateManifest(new String(data,java.nio.charset.StandardCharsets.UTF_8));PackageInfo current=own();if(!m.certificate.equals(certificate(current)))throw new SecurityException("Bản mới khác khóa ký. Hãy tải bản chuyển đổi từ trang chính thức; không tự cài đè.");
   ui(()->{latest=m;status.setText(m.code>code(current)?"Có phiên bản "+m.version+(m.notes.isEmpty()?"":"\n"+m.notes):"Bạn đang dùng phiên bản mới nhất ("+BuildConfig.VERSION_NAME+").");if(m.code>code(current)){install.setText("Tải và cài đặt "+m.version);install.setVisibility(android.view.View.VISIBLE);}});
  }catch(Exception e){ui(()->status.setText("Chưa kiểm tra được cập nhật: "+e.getMessage()));}finally{connection=null;ui(()->busy(false));}
 });}
 void downloadOrInstall(){if(closed||working||latest==null||!idle())return;if(ready!=null){install();return;}UpdateManifest m=latest;busy(true);progress.setIndeterminate(false);progress.setProgress(0);status.setText("Đang tải ứng dụng…");worker.execute(()->{
  File partial=new File(activity.getCacheDir(),"update.part");File complete=new File(activity.getCacheDir(),"update.apk");
  try{HttpURLConnection c=open(m.url);MessageDigest hash=MessageDigest.getInstance("SHA-256");long total=0,last=-1;
   try(InputStream in=c.getInputStream();OutputStream out=new FileOutputStream(partial)){reading=in;byte[] b=new byte[65536];for(int n;(n=in.read(b))!=-1;){if(closed)return;total+=n;if(total>m.size)throw new IOException("Dung lượng APK không đúng");hash.update(b,0,n);out.write(b,0,n);int pct=(int)(100*total/m.size);if(pct!=last){last=pct;ui(()->{progress.setProgress(pct);status.setText("Đang tải ứng dụng: "+pct+"%");});}}}finally{reading=null;c.disconnect();}
   if(total!=m.size||!hex(hash.digest()).equals(m.sha))throw new SecurityException("File tải chưa đầy đủ hoặc sai SHA-256");
   PackageInfo archive=activity.getPackageManager().getPackageArchiveInfo(partial.getPath(),flags());PackageInfo current=own();
   if(archive==null||!activity.getPackageName().equals(archive.packageName)||code(archive)!=m.code||code(archive)<=code(current)||!m.certificate.equals(certificate(archive))||!m.certificate.equals(certificate(current)))throw new SecurityException("APK sai ứng dụng, phiên bản hoặc chữ ký");
   if(!partial.renameTo(complete))throw new IOException("Không lưu được bản cập nhật");
   ui(()->{ready=complete;busy(false);install.setText("Cài bản "+m.version);status.setText("Đã kiểm tra file và chữ ký. Android sẽ hỏi xác nhận cài đặt.");install();});
  }catch(Exception e){ui(()->status.setText("Chưa cập nhật được: "+e.getMessage()));}finally{partial.delete();connection=null;ui(()->busy(false));}
 });}
 void install(){if(closed||ready==null||!ready.isFile()||!idle())return;try{
  if(!activity.getPackageManager().canRequestPackageInstalls()){new AlertDialog.Builder(activity).setTitle("Cho phép cập nhật ứng dụng").setMessage("Trong màn hình Android tiếp theo, cho phép Kết nối máy in cài bản cập nhật. Chỉ mở khi bạn đồng ý.").setNegativeButton("Để sau",null).setPositiveButton("Mở cài đặt",(d,w)->{awaitingPermission=true;try{activity.startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,Uri.parse("package:"+activity.getPackageName())));}catch(Exception e){awaitingPermission=false;status.setText("Hãy mở Cài đặt Android và cho phép ứng dụng cài bản cập nhật.");}}).show();return;}
  Uri uri=Uri.parse("content://"+activity.getPackageName()+".updates/update.apk");Intent intent=new Intent(Intent.ACTION_VIEW).setDataAndType(uri,"application/vnd.android.package-archive").addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);intent.setClipData(ClipData.newRawUri("APK",uri));activity.startActivity(intent);status.setText("Xác nhận cập nhật trong hộp thoại Android. IP đã lưu được giữ nguyên.");
 }catch(Exception e){status.setText("Không mở được trình cài đặt: "+e.getMessage());}}
 void resume(){if(awaitingPermission){awaitingPermission=false;if(activity.getPackageManager().canRequestPackageInstalls())install();else status.setText("Chưa cấp quyền cài đặt. Có thể bấm Cài bản mới để thử lại.");}}
 void close(){closed=true;main.removeCallbacksAndMessages(null);InputStream in=reading;if(in!=null)try{in.close();}catch(IOException ignored){}HttpURLConnection c=connection;if(c!=null)c.disconnect();worker.shutdownNow();}
}
