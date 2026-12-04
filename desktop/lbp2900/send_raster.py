#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Submit a PWG/URF raster job to LBP2900 Service Edition."""
import argparse
from itertools import chain
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import uuid
import zlib


HEADER = struct.Struct("!4sBBH16sIIII")
ACK, ERROR = 7, 8
END_PAGE, END_JOB = 4, 5


def read_frame(stream):
    header = stream.read(HEADER.size)
    if not header:
        return None
    if len(header) != HEADER.size:
        raise ValueError("Incomplete LBP2900 frame header")
    magic, version, kind, flags, job, page, block, size, crc = HEADER.unpack(header)
    if magic != b"LBPS" or version != 1 or flags or size > 87000:
        raise ValueError("Invalid LBP2900 frame")
    payload = stream.read(size)
    if len(payload) != size or zlib.crc32(payload) != crc:
        raise ValueError("Incomplete or corrupt LBP2900 frame body")
    return kind, job, page, block, payload, header


def send_job(host, port, spool, progress, connection=lambda sock: None, canceled=lambda: False):
    first = read_frame(spool)
    if first is None or first[0] != 1:
        raise ValueError("Encoder did not produce a complete first page")
    with socket.create_connection((host, port), timeout=10) as sock:
        connection(sock)
        sock.settimeout(135)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        with sock.makefile("rb") as replies:
            for frame in chain((first,), iter(lambda: read_frame(spool), None)):
                kind, job, page, block, payload, header = frame
                if canceled():
                    raise InterruptedError("Print canceled")
                sock.sendall(header + payload)
                response = read_frame(replies)
                if response is None or response[1:4] != (job, page, block):
                    raise RuntimeError("ESP reply missing or mismatched. Print result may be unknown.")
                reply_kind, _, _, _, reply_body, _ = response
                if reply_kind == ERROR:
                    raise RuntimeError(f"ESP rejected page {page}, block {block} ({reply_body.hex()})")
                if reply_kind != ACK or reply_body:
                    raise RuntimeError("Invalid ESP acknowledgment")
                if kind == END_PAGE:
                    progress(page)
                if kind == END_JOB:
                    return page
    raise ValueError("Spool has no end-of-job frame")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("raster", type=Path)
    parser.add_argument("--port", type=int, default=9163)
    default_name = "lbp2900-raster.exe" if os.name == "nt" else "lbp2900-raster"
    parser.add_argument("--encoder", type=Path, default=Path(__file__).with_name(default_name))
    args = parser.parse_args()

    with args.raster.open("rb") as source, tempfile.TemporaryFile() as spool:
        subprocess.run([str(args.encoder.resolve()), uuid.uuid4().hex],
                       stdin=source, stdout=spool, check=True, timeout=300)
        spool.seek(0)
        count = send_job(args.host, args.port, spool,
                         lambda page: print(f"ESP accepted page {page}", flush=True))
        print(f"CAPT job completed for {count} pages")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
