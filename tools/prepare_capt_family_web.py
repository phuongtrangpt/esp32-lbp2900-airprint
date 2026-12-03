#!/usr/bin/env python3
"""Stage immutable printer prototypes without rebuilding stable firmware."""
import argparse, hashlib, io, json, shutil, subprocess, sys, tempfile
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile
ROOT = Path(__file__).resolve().parents[1]
COMMIT = 'c4d34ae1d280d0993fcdebc0c4d6732ae72b0c71'
TAG = 'capt-family-test2-c4d34ae'
DIGESTS = {
    'lbp6000': '11cf28125201ea86e45f67ed57408e8833c77f84524c0e8710744bfa99d76515',
    'lbp6200': 'b8b1efa9aca30d63d96b7e195dc49812e0e2c40f480cc9bf6a85954b93e69fc6',
    'lbp3010': '87a3eda80e88681e74e117e999f1a573024cf046657d864f410f601062d9338b',
}
LBP3300 = {
    'commit': '7ede3a975f9f7e49cdf6c47a748926fd65c29673',
    'tag': 'canon-lbp3300-usb-diag',
    'archive': 'Canon-LBP3300-USB-DIAG.zip',
    'digest': 'b380ddea7d8dcfb3f14497cca5e3d21fa16cd8eb239c0d5bc480dd28f28d144b',
    'version': '0.1.2-lbp3300-diag',
    'ota': True,
}

LBP6300 = {
    'commit': '63e4ed4357b92b67b3f3da43d6124e18611707cd',
    'tag': 'canon-lbp6300-usb-test1',
    'archive': 'Canon-LBP6300-USB-TEST1.zip',
    'digest': 'a4c3f533cde679645b876c7ba23bf9ec08b669e299b4eaf56f4e9032a719141f',
    'version': '0.1.0-lbp6300-test1',
    'ota': True,
}

HP_P100X = {
    'commit': 'cc49cb7dd4af59ae7cf824718481d5280abd3d1a',
    'tag': 'hp-p100x-usb-test1',
    'archive': 'HP-P100x-USB-TEST1.zip',
    'digest': '3695de9edb3e87b98761f21fdb9dd34faac5e860e29493c238eb7b013695a68c',
    'version': '0.1.0-hp-p100x-test1',
    'ota': True,
}


def package_for(profile):
    if profile == 'hp_p100x':
        return HP_P100X
    if profile == 'lbp6300':
        return LBP6300
    if profile == 'lbp3300':
        return LBP3300
    return dict(commit=COMMIT, tag=TAG, archive=f'{profile}-USB-TEST.zip',
                digest=DIGESTS[profile], version=f'0.1.1-{profile}-test2', ota=False)


def stage(profile, raw):
    package = package_for(profile)
    if hashlib.sha256(raw).hexdigest() != package['digest']:
        raise ValueError('Printer prerelease ZIP checksum mismatch: '+profile)
    with tempfile.TemporaryDirectory() as tmp, ZipFile(io.BytesIO(raw)) as z:
        if any(Path(n).is_absolute() or '..' in Path(n).parts for n in z.namelist()):
            raise ValueError('Unsafe ZIP entry')
        z.extractall(tmp)
        folder = Path(tmp) if profile == 'hp_p100x' else Path(tmp)/profile
        source = folder if profile == 'hp_p100x' else folder/'firmware'
        manifest=json.loads((source/'manifest.json').read_text())
        app=(source/'firmware.bin').read_bytes()
        if ((folder/'BUILD_COMMIT.txt').read_text().strip()!=package['commit']
            or manifest['profile']!=profile or manifest['chip']!='esp32s3'
            or manifest['flash_size']!='16MB' or manifest['physical_printer_tested'] is not False
            or manifest['version']!=package['version']
            or app[48:80].split(b'\0')[0]!=package['version'].encode()
            or app[80:112].split(b'\0')[0]!=('vietphuong_'+profile).encode()):
            raise ValueError('Wrong printer profile, build or flash layout')
        if package['ota']:
            official = f'https://esp.vietphuong.io.vn/firmware/{profile}/'.encode()
            for endpoint in (b'ota-manifest.json', b'firmware.bin'):
                if official + endpoint + b'\0' not in app:
                    raise ValueError('Prototype does not use its official OTA route')
        dest=ROOT/'installer/public/firmware'/profile
        subprocess.run([sys.executable,str(ROOT/'tools/prepare_web_installer.py'),
            '--source',str(source),'--dest',str(dest)],check=True)
        web=json.loads((dest/'web-manifest.json').read_text())
        web.update(usbOnly=not package['ota'],physicalPrinterTested=False,sourceCommit=package['commit'])
        if profile == 'hp_p100x':
            web['hpBootstrapEmbedded'] = True
        (dest/'web-manifest.json').write_text(json.dumps(web,indent=2)+'\n')
        ota_path = dest/'ota-manifest.json'
        if package['ota']:
            ota = json.loads(ota_path.read_text())
            if profile == 'hp_p100x':
                ota['notes'] = 'HP P100x TEST1: in thử A4 qua AirPrint/IPP. ESP tự chọn file khởi động theo mã USB.'
            elif profile == 'lbp6300':
                ota['notes'] = 'LBP6300dn TEST1: thử in A4 một mặt. Gửi báo cáo lỗi sau khi in thử nếu cần.'
            else:
                ota['notes'] = 'LBP3300: thêm nhật ký chẩn đoán lỗi báo hết giấy. Sau khi cập nhật, bấm BOOT một lần rồi tải báo cáo tại mục Nhật ký trên ESP.'
            ota_path.write_text(json.dumps(ota,indent=2,ensure_ascii=False)+'\n')
            (dest/'firmware-merged.bin').unlink(missing_ok=True)
        else:
            ota_path.unlink()
        names=sorted(p.name for p in dest.iterdir() if p.is_file() and p.name!='SHA256SUMS')
        (dest/'SHA256SUMS').write_text(''.join(hashlib.sha256((dest/n).read_bytes()).hexdigest()+'  '+n+'\n' for n in names))
        print(f"{profile}: pinned prototype staged (USB{' and OTA' if package['ota'] else ' only'})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archives-dir', type=Path)
    parser.add_argument('--profile', choices=(*DIGESTS, 'lbp3300', 'lbp6300', 'hp_p100x'), action='append')
    args = parser.parse_args()
    for profile in args.profile or DIGESTS:
        package = package_for(profile)
        name = package['archive']
        if args.archives_dir:
            raw = (args.archives_dir / name).read_bytes()
        else:
            url = ('https://github.com/phuongtrangpt/esp32-lbp2900-airprint/releases/download/'
                   + package['tag'] + '/' + name)
            with urlopen(url, timeout=60) as response:
                raw = response.read(5*1024*1024)
        stage(profile, raw)


if __name__ == '__main__':
    main()
