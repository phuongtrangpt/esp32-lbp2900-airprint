"""Stage the pinned HP P1006 firmware for direct printing or Print Connect."""
import argparse,hashlib,json,subprocess,sys,zipfile
from pathlib import Path
p = argparse.ArgumentParser()
p.add_argument('--release-dir', type=Path, required=True)
p.add_argument('--profile', choices=('hp', 'hp_pc'), default='hp_pc')
a = p.parse_args()
profile = a.profile
pin_name = 'hp-direct-release.json' if profile == 'hp' else 'hp-pc-esp-release.json'
metadata_name = 'hp-direct-release.json' if profile == 'hp' else 'esp-release.json'
display_name = 'HP LaserJet P1006 ESP 32' if profile == 'hp' else 'HP P1006 Print Connect ESP 32'
root=Path(__file__).resolve().parents[2]
pin=json.loads((root/'installer'/pin_name).read_text())
assert json.loads((a.release_dir/metadata_name).read_text())==pin
name=pin['file'];assert Path(name).name==name
archive=a.release_dir/name
assert archive.stat().st_size==pin['size'] and hashlib.sha256(archive.read_bytes()).hexdigest()==pin['sha256']
source=root/'firmware'/f'{profile}-ota-release';source.mkdir(parents=True,exist_ok=True)
with zipfile.ZipFile(archive) as z:
 for info in z.infolist():
  assert Path(info.filename).name==info.filename and info.file_size<32*1024*1024
  (source/info.filename).write_bytes(z.read(info))
m=json.loads((source/'manifest.json').read_text());assert m['profile']==profile and m['version']==pin['version']
b=(source/'firmware.bin').read_bytes()
assert b[48:80].split(b'\0')[0].decode()==pin['version'] and b[80:112].split(b'\0')[0]==f'vietphuong_{profile}'.encode()
for endpoint in ('ota-manifest.json','firmware.bin'):
 assert (f'https://esp.vietphuong.io.vn/firmware/{profile}/{endpoint}').encode()+b'\0' in b
 assert (f'https://phuongtrangpt.github.io/esp32-lbp2900-airprint/firmware/{profile}/{endpoint}').encode() not in b
if profile == 'hp':
    subprocess.run(
        [sys.executable, str(root / 'tools/prepare_hp_firmware.py'),
         '--out', str(root / 'src/hp_p1006.dl')],
        check=True,
    )
dest=root/'installer/public/firmware'/profile
subprocess.run([sys.executable,str(root/'tools/prepare_web_installer.py'),'--source',str(source),'--dest',str(dest)],check=True)
web=json.loads((dest/'web-manifest.json').read_text());web.update(usbOnly=False,hpBootstrapEmbedded=True,name=display_name)
(dest/'web-manifest.json').write_text(json.dumps(web,indent=2)+'\n')
ota=json.loads((dest/'ota-manifest.json').read_text());ota['notes']='Cài Wi-Fi với IP động hoặc IP tĩnh. Sao chép IP rồi bấm Hoàn tất để đóng hotspot.'
(dest/'ota-manifest.json').write_text(json.dumps(ota,indent=2,ensure_ascii=False)+'\n')
(dest/'firmware-merged.bin').unlink(missing_ok=True)
(dest/'SHA256SUMS').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.name+'\n' for f in sorted(dest.iterdir()) if f.name!='SHA256SUMS'))
print(f'{display_name} firmware staged for USB and OTA.')
