package vn.io.vietphuong.printconnect;
import android.content.Context;
import androidx.test.platform.app.InstrumentationRegistry;
import org.junit.Test;
import static org.junit.Assert.*;
public class UpgradeStateTest {
 @Test public void savedIpSurvivesInstallOverExistingApp()throws Exception{
  Context c=InstrumentationRegistry.getInstrumentation().getTargetContext();long version=AppUpdater.code(c.getPackageManager().getPackageInfo(c.getPackageName(),0));
  if(version==5){assertTrue(c.getSharedPreferences("settings",0).edit().putString("host","192.168.10.34").commit());assertTrue(c.getSharedPreferences("updates",0).edit().putBoolean("automatic",false).commit());}
  else assertEquals(6,version);
  assertEquals("192.168.10.34",Settings.host(c));assertFalse(c.getSharedPreferences("updates",0).getBoolean("automatic",true));
 }
}
