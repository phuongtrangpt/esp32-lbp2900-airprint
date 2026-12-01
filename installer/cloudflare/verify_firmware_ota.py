"""Compare live USB and OTA manifests and app bytes to staged release assets."""
import hashlib
import json
from pathlib import Path
import sys
import urllib.request


def fetch(base, route):
    url = f"{base}/{route}"
    request = urllib.request.Request(url, headers={"User-Agent": "ESP32 HTTP Client/1.0"})
    with urllib.request.urlopen(request, timeout=60) as response:
        assert response.status == 200 and response.geturl() == url, url
        data = response.read(4 * 1024 * 1024 + 1)
        assert len(data) <= 4 * 1024 * 1024, url
        return data


def verify(base, staged, profile):
    route = f"firmware/{profile}"
    files = staged / route
    ota = json.loads(fetch(base, f"{route}/ota-manifest.json"))
    app = fetch(base, f"{route}/firmware.bin")
    assert ota == json.loads((files / "ota-manifest.json").read_text()), profile
    assert app == (files / "firmware.bin").read_bytes(), profile
    assert ota["profile"] == profile and ota["file"] == "firmware.bin", profile
    assert len(app) == ota["size"], profile
    assert hashlib.sha256(app).hexdigest() == ota["sha256"], profile
    if profile != "hp_pc_lan":
        web = json.loads(fetch(base, f"{route}/web-manifest.json"))
        assert web == json.loads((files / "web-manifest.json").read_text()), profile
        assert web["version"] == ota["version"] and web.get("usbOnly", False) is False, profile
        parts = web["builds"][0]["parts"]
        assert [part["offset"] for part in parts] == [0, 0xF000, 0x20000], profile
        for part in parts:
            payload = fetch(base, f"{route}/{part['path']}")
            assert hashlib.sha256(payload).hexdigest() == part["sha256"], part["path"]
        assert ota["sha256"] == parts[-1]["sha256"], profile
    assert app[48:80].split(b"\0")[0].decode() == ota["version"], profile
    assert app[80:112].split(b"\0")[0].decode() == f"vietphuong_{profile}", profile
    print(f"LIVE PASS {base} {profile} {ota['version']} {ota['sha256']}")


if __name__ == "__main__":
    for profile in sys.argv[3:] or ("canon", "hp", "hp_pc"):
        verify(sys.argv[1].rstrip("/"), Path(sys.argv[2]), profile)
