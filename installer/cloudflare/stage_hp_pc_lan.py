"""Stage the checked LAN beta for private USB flashing and public device OTA."""
import hashlib
import json
from pathlib import Path
import shutil
import sys

source = Path(sys.argv[1]) / 'hp_pc_lan_web'
public = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[1] / 'public'
profile = 'hp_pc_lan'
version = '1.0.4-connect-lan-beta4'
web = json.loads((source / 'web-manifest.json').read_text())
ota = json.loads((source / 'ota-manifest.json').read_text())
image = (source / 'firmware.bin').read_bytes()
assert web['version'] == ota['version'] == version and ota['profile'] == profile
assert ota['file'] == 'firmware.bin' and ota['size'] == len(image)
assert hashlib.sha256(image).hexdigest() == ota['sha256']
assert image[48:80].split(b'\0')[0].decode() == version
assert image[80:112].split(b'\0')[0] == b'vietphuong_hp_pc_lan'
for filename in ('ota-manifest.json', 'firmware.bin'):
    assert f'https://esp.vietphuong.io.vn/firmware/{profile}/{filename}'.encode() + b'\0' in image

private = public / 'fw-noi-bo' / 'firmware'
private.mkdir(parents=True, exist_ok=True)
build, = web['builds']
assert build['chipFamily'] == 'ESP32-S3' and build['serialType'] == 'uart'
expected_offsets = {'system.bin': 0, 'ota_data_initial.bin': 0xf000, 'firmware.bin': 0x20000}
assert {part['path']: part['offset'] for part in build['parts']} == expected_offsets
for part in build['parts']:
    name = part['path']
    assert hashlib.sha256((source / name).read_bytes()).hexdigest() == part['sha256']
    shutil.copyfile(source / name, private / name)
shutil.copyfile(source / 'web-manifest.json', private / 'web-manifest.json')
ota_dir = public / 'firmware' / profile
ota_dir.mkdir(parents=True, exist_ok=True)
for filename in ('ota-manifest.json', 'firmware.bin'):
    shutil.copyfile(source / filename, ota_dir / filename)
print(f'LAN OTA and USB firmware verified: {version}')
