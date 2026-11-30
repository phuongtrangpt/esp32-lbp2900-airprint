#!/usr/bin/env python3
"""Verify and embed third-party HP printer firmware on the build machine."""
import argparse
import hashlib
import io
import tarfile
import urllib.request
from pathlib import Path

MODELS = {
    "P1005": (222779, "bee151ceaa27cb54e3bf632b01e66023b6ce3c9ff86c13f6699d4e4d796fde6a"),
    "P1006": (222891, "b9293c793ea8666b6ea9fd624c2bb1f00ef697c3e710cf1189396442df7ad2a2"),
}
PJL_ACL = b"\x1b%-12345X@PJL ENTER LANGUAGE=ACL\r\n\0\xac\xc0\xde"


def valid(data, model="P1006"):
    size, digest = MODELS[model]
    return len(data) == size and hashlib.sha256(data).hexdigest() == digest


def prepare(out, source=None, model="P1006"):
    out = Path(out)
    if out.exists() and valid(out.read_bytes(), model):
        return
    if source:
        dl = Path(source).read_bytes()
    else:
        url = f"https://www.quirinux.org/printers/sihp{model}.tar.gz"
        with urllib.request.urlopen(url, timeout=40) as response:
            archive = response.read(300 * 1024 + 1)
        if len(archive) > 300 * 1024:
            raise ValueError("HP archive too large")
        with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
            member = tar.getmember(f"sihp{model}.img")
            if not member.isfile() or member.size > 256 * 1024:
                raise ValueError("Invalid HP payload")
            with tar.extractfile(member) as stream:
                img = stream.read()
        if img[8:12] != b"\x7fELF":
            raise ValueError("Invalid HP image")
        dl = PJL_ACL + (len(img) - 8).to_bytes(4, "big") + img + b"\x1b%-12345X"
    if not valid(dl, model):
        raise ValueError(f"HP {model} SHA-256 mismatch; refusing build")
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(".tmp")
    tmp.write_bytes(dl)
    tmp.replace(out)
    print(f"HP {model}: embedded payload verified ({len(dl)} bytes)")


def generate_c(out, model="P1006"):
    data = Path(out).read_bytes()
    if not valid(data, model):
        raise ValueError(f"Invalid embedded HP {model} data")
    name = f"hp_{model.lower()}_blob"
    lines = [",".join(f"0x{value:02x}" for value in data[i:i+24]) for i in range(0, len(data), 24)]
    text = (
        "#include <stddef.h>\n#include <stdint.h>\n"
        "#if !defined(PRINTSERVER_PROFILE_CANON) && !defined(PRINTSERVER_PROFILE_PIXMA) "
        "&& !defined(PRINTSERVER_PROFILE_STANDARD)\n"
        f"const uint8_t {name}[] = {{\n" + ",\n".join(lines) + "\n};\n"
        f"const size_t {name}_size = sizeof({name});\n#endif\n"
    )
    dest = Path(out).with_name(f"{name}.c")
    if not dest.exists() or dest.read_text() != text:
        dest.write_text(text)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True)
    parser.add_argument("--source")
    parser.add_argument("--model", choices=MODELS, default="P1006")
    args = parser.parse_args()
    prepare(args.out, args.source, args.model)
    generate_c(args.out, args.model)
