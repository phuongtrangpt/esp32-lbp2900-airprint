"""Stage only the dedicated Print Connect OTA-host repair; retain all apps."""
import argparse,hashlib,json,shutil,subprocess,sys,zipfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--release-dir',type=Path,required=True);a=p.parse_args()
root=Path(__file__).resolve().parents[2]
pin=json.loads((root/'installer/hp-pc-esp-release.json').read_text())
assert json.loads((a.release_dir/'esp-release.json').read_text())==pin
name=pin['file'];assert Path(name).name==name
archive=a.release_dir/name
assert archive.stat().st_size==pin['size'] and hashlib.sha256(archive.read_bytes()).hexdigest()==pin['sha256']
source=root/'firmware/hp-pc-ota';source.mkdir(parents=True,exist_ok=True)
with zipfile.ZipFile(archive) as z:
 for info in z.infolist():
  assert Path(info.filename).name==info.filename and info.file_size<32*1024*1024
  (source/info.filename).write_bytes(z.read(info))
m=json.loads((source/'manifest.json').read_text());assert m['profile']=='hp_pc' and m['version']==pin['version']
b=(source/'firmware.bin').read_bytes()
assert b[48:80].split(b'\0')[0].decode()==pin['version'] and b[80:112].split(b'\0')[0]==b'vietphuong_hp_pc'
for endpoint in ('ota-manifest.json','firmware.bin'):
 assert ('https://esp.vietphuong.io.vn/firmware/hp_pc/'+endpoint).encode()+b'\0' in b
 assert ('https://phuongtrangpt.github.io/esp32-lbp2900-airprint/firmware/hp_pc/'+endpoint).encode() not in b
dest=root/'installer/public/firmware/hp_pc'
subprocess.run([sys.executable,str(root/'tools/prepare_web_installer.py'),'--source',str(source),'--dest',str(dest)],check=True)
web=json.loads((dest/'web-manifest.json').read_text());web.update(usbOnly=False,hpBootstrapEmbedded=True,name='HP P1006 Print Connect ESP 32')
(dest/'web-manifest.json').write_text(json.dumps(web,indent=2)+'\n')
ota=json.loads((dest/'ota-manifest.json').read_text());ota['notes']='Sửa địa chỉ OTA sang esp.vietphuong.io.vn. Bản 1.0.1/1.0.2 cần nạp USB một lần. Giữ nguyên xử lý in và các ứng dụng Windows/Android.'
(dest/'ota-manifest.json').write_text(json.dumps(ota,indent=2,ensure_ascii=False)+'\n')
(dest/'firmware-merged.bin').unlink(missing_ok=True)
(dest/'SHA256SUMS').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in sorted(dest.iterdir()) if f.name!='SHA256SUMS'))
print('HP Print Connect 1.0.3 staged: correct embedded OTA host, USB/OTA hashes, apps unchanged.')
