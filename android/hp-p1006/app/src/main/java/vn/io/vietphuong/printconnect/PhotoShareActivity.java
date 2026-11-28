// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.printconnect;
import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.print.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;

/** Explicit Share receiver and SAF picker; reads only content URIs granted by the user. */
public final class PhotoShareActivity extends Activity {
 final ExecutorService worker=Executors.newSingleThreadExecutor();final Handler main=new Handler(Looper.getMainLooper());final List<File> images=new ArrayList<>();volatile boolean closed;volatile InputStream reading;File cache;boolean handedToPrinter;
 static List<Uri> uris(Intent intent){
  LinkedHashSet<Uri> result=new LinkedHashSet<>();
  if(Intent.ACTION_SEND_MULTIPLE.equals(intent.getAction())){ArrayList<Uri> list=intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);if(list!=null)result.addAll(list);}
  else{Uri single=intent.getParcelableExtra(Intent.EXTRA_STREAM);if(single!=null)result.add(single);}
  if(intent.getClipData()!=null)for(int i=0;i<intent.getClipData().getItemCount();i++){Uri uri=intent.getClipData().getItemAt(i).getUri();if(uri!=null)result.add(uri);}
  if(result.isEmpty()&&intent.getData()!=null)result.add(intent.getData());
  if(result.size()>PhotoPdf.MAX_PHOTOS)throw new IllegalArgumentException("Tối đa 100 ảnh mỗi lệnh");
  for(Uri uri:result)if(uri==null||!"content".equals(uri.getScheme()))throw new IllegalArgumentException("Chỉ nhận ảnh được chia sẻ từ Thư viện hoặc trình chọn ảnh");return new ArrayList<>(result);
 }
 void error(String message){if(closed||isFinishing())return;new AlertDialog.Builder(this).setTitle("Không thể in ảnh").setMessage(message).setPositiveButton("Đóng",(d,w)->finish()).setOnCancelListener(d->finish()).show();}
 @Override public void onCreate(Bundle state){super.onCreate(state);
  // Transparent relay: deliberately no content view, title, buttons or loading panel.
  try{cache=File.createTempFile("vp-photos-","",getCacheDir());if(!cache.delete()||!cache.mkdir())throw new IOException("Không tạo được thư mục ảnh tạm");
   if(Intent.ACTION_SEND.equals(getIntent().getAction())||Intent.ACTION_SEND_MULTIPLE.equals(getIntent().getAction()))load(uris(getIntent()));
   else if(state==null){Intent choose=new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true);startActivityForResult(choose,37);}
  }catch(Exception e){error("Không nhận được ảnh: "+e.getMessage());}
 }
 @Override protected void onActivityResult(int request,int result,Intent data){super.onActivityResult(request,result,data);if(request==37){if(result!=RESULT_OK||data==null){finish();return;}try{load(uris(data));}catch(Exception e){error(e.getMessage());}}}
 void load(List<Uri> sources){if(sources.isEmpty()){error("Không có ảnh được chia sẻ");return;}worker.execute(()->{
  try{long total=0;for(Uri uri:sources){if(closed)return;File file=File.createTempFile("photo-",".image",cache);long one=0;
    try(InputStream in=getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(file)){if(in==null)throw new IOException("Không mở được ảnh");reading=in;byte[] block=new byte[65536];for(int n;(n=in.read(block))!=-1;){if(closed)return;one+=n;total+=n;if(one>64L*1024*1024||total>Transport.MAX)throw new IOException("Ảnh quá lớn; tối đa 64 MiB/ảnh, 256 MiB mỗi lệnh");out.write(block,0,n);}}
    finally{reading=null;}images.add(file);
   }
   main.post(()->{if(!closed)startPrint();});
  }catch(Exception e){main.post(()->{if(!closed)error("Không nhận được ảnh: "+e.getMessage());});}
 });}
 void startPrint(){if(images.isEmpty()||closed||handedToPrinter)return;try{
  PrintAttributes attrs=new PrintAttributes.Builder().setMediaSize(PrintAttributes.MediaSize.ISO_A4).setResolution(new PrintAttributes.Resolution("300","300 dpi",300,300)).setColorMode(PrintAttributes.COLOR_MODE_MONOCHROME).setMinMargins(new PrintAttributes.Margins(160,160,160,160)).build();
  PhotoPrintAdapter adapter=new PhotoPrintAdapter(images,cache,()->{handedToPrinter=false;cleanup();finish();});((PrintManager)getSystemService(PRINT_SERVICE)).print("Ảnh HP P1006",adapter,attrs);handedToPrinter=true;
 }catch(Exception e){error("Không mở được hộp thoại in: "+e.getMessage());}}
 void cleanup(){if(cache==null)return;File[] files=cache.listFiles();if(files!=null)for(File f:files)f.delete();cache.delete();}
 @Override protected void onDestroy(){closed=true;InputStream in=reading;if(in!=null)try{in.close();}catch(IOException ignored){}if(!handedToPrinter)worker.execute(this::cleanup);worker.shutdown();super.onDestroy();}
}
