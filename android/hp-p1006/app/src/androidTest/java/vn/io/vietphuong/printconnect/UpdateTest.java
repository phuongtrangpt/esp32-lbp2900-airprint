package vn.io.vietphuong.printconnect;
import android.content.*;
import android.content.pm.*;
import android.net.Uri;
import androidx.test.platform.app.InstrumentationRegistry;
import org.json.JSONObject;
import org.junit.Test;
import java.io.*;
import static org.junit.Assert.*;

public class UpdateTest {
 JSONObject record()throws Exception{return new JSONObject().put("version","0.2.1").put("version_code",6).put("package_id","vn.io.vietphuong.printconnect").put("signing_certificate_sha256",String.join("",java.util.Collections.nCopies(64,"a"))).put("apk",new JSONObject().put("file","Ket-Noi-May-In-0.2.1.apk").put("size",350000).put("sha256",String.join("",java.util.Collections.nCopies(64,"b"))));}
 void reject(JSONObject j)throws Exception{try{new UpdateManifest(j.toString());fail("invalid metadata accepted");}catch(IllegalArgumentException|org.json.JSONException expected){}}
 @Test public void officialOriginOnly()throws Exception{UpdateManifest m=new UpdateManifest(record().toString());assertEquals("https://esp.vietphuong.io.vn/software/Ket-Noi-May-In-0.2.1.apk",m.url.toString());assertEquals(6,m.code);for(String file:new String[]{"../app.apk","https://evil.example/app.apk","a/b.apk","app.apk?url=evil","app.txt"}){JSONObject j=record();j.getJSONObject("apk").put("file",file);reject(j);}}
 @Test public void rejectWrongPackageHashSizeAndVersion()throws Exception{JSONObject j=record().put("package_id","other.app");reject(j);j=record();j.getJSONObject("apk").put("size",UpdateManifest.MAX_APK+1);reject(j);j=record();j.getJSONObject("apk").put("sha256","bad");reject(j);reject(record().put("version_code",0));reject(record().put("version_code",1.5));reject(record().put("signing_certificate_sha256","bad"));}
 @Test public void ownSigningIdentityAndInstallPermission()throws Exception{Context c=InstrumentationRegistry.getInstrumentation().getTargetContext();PackageInfo own=c.getPackageManager().getPackageInfo(c.getPackageName(),AppUpdater.flags());assertTrue(AppUpdater.certificate(own).matches("[a-f0-9]{64}"));assertEquals(5,AppUpdater.code(own));PackageInfo requested=c.getPackageManager().getPackageInfo(c.getPackageName(),PackageManager.GET_PERMISSIONS);assertTrue(java.util.Arrays.asList(requested.requestedPermissions).contains("android.permission.REQUEST_INSTALL_PACKAGES"));ProviderInfo provider=c.getPackageManager().resolveContentProvider(c.getPackageName()+".updates",0);assertNotNull(provider);assertFalse(provider.exported);assertTrue(provider.grantUriPermissions);}
 @Test public void installerCanReadOnlyExactCachedApk()throws Exception{Context c=InstrumentationRegistry.getInstrumentation().getTargetContext();File file=new File(c.getCacheDir(),"update.apk");assertFalse(file.exists());try{try(OutputStream out=new FileOutputStream(file)){out.write(new byte[]{1,2,3});}Uri uri=Uri.parse("content://"+c.getPackageName()+".updates/update.apk");try(InputStream in=c.getContentResolver().openInputStream(uri)){assertEquals(1,in.read());}for(String path:new String[]{"/../settings","/settings","/update.part"}){try{c.getContentResolver().openFileDescriptor(Uri.parse("content://"+c.getPackageName()+".updates"+path),"r");fail("private path accepted");}catch(FileNotFoundException expected){}}try{c.getContentResolver().openFileDescriptor(uri,"w");fail("write accepted");}catch(FileNotFoundException expected){}}finally{file.delete();}}
}
