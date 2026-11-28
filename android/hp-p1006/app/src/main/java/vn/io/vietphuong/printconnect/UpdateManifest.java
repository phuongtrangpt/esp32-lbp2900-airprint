// SPDX-License-Identifier: GPL-3.0-or-later
package vn.io.vietphuong.printconnect;
import org.json.JSONObject;
import java.net.URL;

final class UpdateManifest {
 static final String ORIGIN="https://esp.vietphuong.io.vn";
 static final int MAX_APK=64*1024*1024;
 final long code,size;final String version,sha,certificate,notes;final URL url;
 UpdateManifest(String json)throws Exception{
  JSONObject j=new JSONObject(json),apk=j.getJSONObject("apk");
  if(!(j.get("version_code") instanceof Integer||j.get("version_code") instanceof Long)||!(apk.get("size") instanceof Integer||apk.get("size") instanceof Long))throw new IllegalArgumentException("Phiên bản hoặc dung lượng không hợp lệ");
  code=j.getLong("version_code");version=j.getString("version");size=apk.getLong("size");sha=apk.getString("sha256");certificate=j.getString("signing_certificate_sha256");notes=j.optString("notes","");
  String name=apk.getString("file");
  if(!"vn.io.vietphuong.printconnect".equals(j.getString("package_id"))||code<1||code>Integer.MAX_VALUE||size<1||size>MAX_APK||!sha.matches("[a-f0-9]{64}")||!certificate.matches("[a-f0-9]{64}")||!name.matches("[A-Za-z0-9][A-Za-z0-9._-]*\\.apk")||!version.matches("[0-9]+\\.[0-9]+\\.[0-9]+")||version.length()>40||notes.length()>4000)throw new IllegalArgumentException("Thông tin cập nhật không hợp lệ");
  url=new URL(ORIGIN+"/software/"+name);
 }
}
