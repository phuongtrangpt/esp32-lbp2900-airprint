from pathlib import Path
from zipfile import ZipFile
import hashlib,json,shutil
root=Path('site')
source=Path('release-source/installer/pcl-beta')
target=root/'pcl-beta'
assert not target.exists()
target.mkdir()
archive=source/'PCL-PS-0.9.13-beta1-N16R8-USB.zip'
digest='0a38f3d11988d223cb2019190fda60a70c75ae74f45f4cefd988908c3999f5e9'
assert hashlib.sha256(archive.read_bytes()).hexdigest()==digest
shutil.copyfile(archive,target/archive.name)
for n in ('index.html','web-manifest.json'):shutil.copyfile(source/n,target/n)
with ZipFile(archive) as z:
 assert z.read('BUILD_COMMIT.txt').decode().strip()=='c029801dde6b1b269e66438813809460e3d2e207'
 for n in ('bootloader.bin','partitions.bin','ota_data_initial.bin','firmware.bin','manifest.json','SHA256SUMS'):
  (target/n).write_bytes(z.read(n))
for line in (target/'SHA256SUMS').read_text().splitlines():
 h,n=line.split();assert hashlib.sha256((target/n).read_bytes()).hexdigest()==h
m=json.loads((target/'manifest.json').read_text())
assert (m['chip'],m['flash_size'],m['profile'],m['version'])==('esp32s3','16MB','standard','0.9.13-pcl-ps-beta1')
web=json.loads((target/'web-manifest.json').read_text())
assert web['new_install_prompt_erase'] is True
assert web['builds']==[{'chipFamily':'ESP32-S3','parts':[{'path':n,'offset':int(offset,16)} for offset,n in m['files'].items()]}]
rootpage=root/'index.html'
old=rootpage.read_bytes()
anchor=b'</header>'
assert old.count(anchor)==1 and b'href="/pcl-beta/"' not in old
link='<div style="text-align:right;padding:6px 0 14px"><a href="/pcl-beta/" style="display:inline-block;padding:9px 16px;border-radius:24px;background:#d7eee5;color:#103638;font:600 15px system-ui;text-decoration:none">PCL/PS · Firmware thử nghiệm</a></div>'.encode()
rootpage.write_bytes(old.replace(anchor,anchor+link,1))
