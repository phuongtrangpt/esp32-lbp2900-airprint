#!/usr/bin/env python3
"""Stage the pinned LBP6030 prerelease for web USB installation and device OTA."""
import argparse
import hashlib
import io
import json
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent.parent
URL = (
    "https://github.com/phuongtrangpt/esp32-lbp2900-airprint/releases/download/"
    "lbp6030-test-04d185fd/Canon-LBP6030-ESP32-EXPERIMENTAL.zip"
)
SHA256 = "3692eef648fd557656ab8b86c64ae665e6baf899c3d7f3f1a5b824da0c8691f1"

VERSION = "0.10.1-lbp6030-usb-diag"
DEVICE_OTA = b"https://phuongtrangpt.github.io/esp32-lbp2900-airprint/firmware/lbp6030/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path)
    args = parser.parse_args()
    if args.archive:
        raw = args.archive.read_bytes()
    else:
        with urlopen(URL, timeout=60) as response:
            raw = response.read(4 * 1024 * 1024)
    if hashlib.sha256(raw).hexdigest() != SHA256:
        raise SystemExit("LBP6030 prerelease ZIP checksum mismatch")

    with ZipFile(io.BytesIO(raw)) as archive:
        info = json.loads(archive.read("manifest.json"))
        merged = archive.read("firmware-merged.bin")
        app = archive.read("firmware.bin")
        ota_selection = archive.read("ota_data_initial.bin")
        if (info["profile"] != "lbp6030" or info["chip"] != "esp32s3"
                or info["flash_size"] != "16MB" or info["physical_printer_tested"] is not False
                or merged[0xf000:0x11000] != ota_selection or merged[0x20000:] != app
                or info["version"] != VERSION or app[48:80].split(b"\0")[0] != VERSION.encode()
                or app[80:112].split(b"\0")[0] != b"vietphuong_lbp6030"
                or any(DEVICE_OTA + endpoint + b"\0" not in app
                       for endpoint in (b"ota-manifest.json", b"firmware.bin"))):
            raise SystemExit("Unexpected LBP6030 profile or flash layout")

        dest = ROOT / "installer/public/firmware/lbp6030"
        dest.mkdir(parents=True, exist_ok=True)
        parts = []
        for name, offset, data in (
            ("system.bin", 0, merged[:0x9000]),
            ("ota_data_initial.bin", 0xf000, ota_selection),
            ("firmware.bin", 0x20000, app),
        ):
            (dest / name).write_bytes(data)
            parts.append({"path": name, "offset": offset, "sha256": hashlib.sha256(data).hexdigest()})
        manifest = {
            "name": "Canon LBP6030 TEST ESP 32",
            "version": info["version"],
            "usbOnly": False,
            "physicalPrinterTested": False,
            "new_install_prompt_erase": True,
            "new_install_improv_wait_time": 20,
            "builds": [{"chipFamily": "ESP32-S3", "serialType": "uart", "parts": parts}],
        }
        (dest / "web-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        ota = {
            "version": VERSION,
            "profile": "lbp6030",
            "file": "firmware.bin",
            "size": len(app),
            "sha256": parts[-1]["sha256"],
            "notes": "LBP6030 thử nghiệm: đổi trình tự khởi động USB và bổ sung nhật ký nhận thiết bị. "
                     "Sau khi khởi động lại, đợi 10 giây rồi tải báo cáo lỗi nếu ESP vẫn chưa nhận máy.",
        }
        (dest / "ota-manifest.json").write_text(json.dumps(ota, indent=2, ensure_ascii=False) + "\n")
        for name in ("LICENSE", "LICENSE.upstream-MIT", "LICENSE.lbp6030-MIT", "LBP6030.md"):
            (dest / name).write_bytes(archive.read(name))
        print("LBP6030 prerelease verified and staged for web USB and device OTA")


if __name__ == "__main__":
    main()
