"""Prepare ONLY the legacy Pages copy. The primary Cloudflare site is out of scope."""
from hashlib import sha256
from pathlib import Path
from urllib.request import urlopen
import json
import sys

LEGACY = 'https://phuongtrangpt.github.io/esp32-lbp2900-airprint/firmware/canon/'
OLD = 'ef6fb139e37b49c41213b7a7c2f9d737c56894c94a9998ca461fce25457e99c5'
NEW = '43c3ed13327b94425bd3a30afee2039910d7a0135cf971556259d0723e06517c'
PIN = '657fd42d6606ef302ee5722f62ad67f16e0e1fe00fbc2a2014e50ca55919a480'


def fetch(name):
    with urlopen(LEGACY+name, timeout=45) as response:
        assert response.status == 200 and response.url == LEGACY+name
        return response.read(4194305)


def stage(site, read=fetch):
    dest = site / 'firmware/canon'
    assert (site / 'index.html').is_file() and dest.is_dir()
    base = read('SHA256SUMS')
    assert sha256(base).hexdigest() == PIN
    for line in base.decode().splitlines():
        digest, name = line.split()
        assert Path(name).name == name
        data = read(name)
        assert sha256(data).hexdigest() == digest
        (dest/name).write_bytes(data)
    (dest/'firmware-merged.bin').unlink(missing_ok=True)
    app = dest/'firmware.bin'
    web = dest/'web-manifest.json'
    w = json.loads(web.read_bytes())
    part = w['builds'][0]['parts'][-1]
    assert w['version'] == '0.9.14' and part['sha256'] == OLD
    assert part['path'] == app.name and part['offset'] == 0x20000
    # On this secondary host only, keep the original USB bytes and checksum
    # under a distinct name. Legacy firmware insists on the literal firmware.bin.
    part['path'] = 'usb-0.9.14.bin'
    app.rename(dest/part['path'])
    web.write_text(json.dumps(w, indent=2)+'\n')
    src = Path(__file__).parent/'canon'
    m = json.loads((src/'ota-manifest.json').read_bytes())
    data = (src/'firmware.bin').read_bytes()
    assert m['profile']=='canon' and m['version']=='0.9.15-beta1' and m['file']==app.name
    assert len(data)==m['size']<4194304 and sha256(data).hexdigest()==m['sha256']==NEW
    assert data[80:112].rstrip(b'\0')==b'vietphuong_canon'
    assert data[48:80].rstrip(b'\0').decode()==m['version']
    for name in ('firmware.bin','ota-manifest.json'):
        (dest/name).write_bytes((src/name).read_bytes())
    for part in w['builds'][0]['parts']:
        assert sha256((dest/part['path']).read_bytes()).hexdigest()==part['sha256']
    (dest/'SHA256SUMS').write_text(''.join(
        f'{sha256(p.read_bytes()).hexdigest()}  {p.name}\n'
        for p in sorted(dest.iterdir()) if p.is_file() and p.name!='SHA256SUMS'))


if __name__=='__main__':
    assert sys.flags.optimize == 0
    stage(Path('legacy-site'))
