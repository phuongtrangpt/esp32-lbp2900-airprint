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
    "lbp6030-test-ea666a78/Canon-LBP6030-ESP32-EXPERIMENTAL.zip"
)
SHA256 = "60f4a2d7c66b901753a5d8abc948701c8d613a24e2dfb2cdba6a54720b74def4"

VERSION = "0.10.4-lbp6030-usb-trace"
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
        for trace in (b"USB descriptor: VID:PID", b"USB SET_CONFIGURATION: requested=",
                      b"USB SET_CONFIGURATION: status=", b"USB using descriptor configuration value"):
            if trace not in app:
                raise SystemExit(f"Missing LBP6030 USB trace: {trace!r}")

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
            "notes": "LBP6030 thử nghiệm: ghi số byte USB OUT, phản hồi Bulk IN và trạng thái cổng sau job. "
                     "Sau khi cập nhật, cắm thẳng máy in. Nếu ESP đã nhận máy, bấm BOOT một lần để in thử.",
        }
        (dest / "ota-manifest.json").write_text(json.dumps(ota, indent=2, ensure_ascii=False) + "\n")
        for name in ("LICENSE", "LICENSE.upstream-MIT", "LICENSE.lbp6030-MIT", "LBP6030.md"):
            (dest / name).write_bytes(archive.read(name))
        print("LBP6030 prerelease verified and staged for web USB and device OTA")


if __name__ == "__main__":
    main()
