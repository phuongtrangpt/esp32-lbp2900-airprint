#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the desktop encoder and client against a simulated firmware socket."""
import argparse
import io
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import uuid

from test_capt_ipp import ipp, white_urf

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "desktop" / "lbp2900"))
from send_raster import ACK, HEADER, read_frame, send_job
from ipp_worker import Server, Service


def simulate(encoded, disconnect):
    received = []
    failure = []
    with socket.socket() as server:
        server.settimeout(5)
        server.bind(("127.0.0.1", 0))
        server.listen(1)

        def handle():
            try:
                client, _ = server.accept()
                with client, client.makefile("rb") as stream:
                    client.settimeout(5)
                    for frame in iter(lambda: read_frame(stream), None):
                        kind, job, page, block, _, _ = frame
                        received.append((kind, page))
                        if disconnect and kind == 3:
                            return
                        client.sendall(HEADER.pack(b"LBPS", 1, ACK, 0, job, page, block, 0, 0))
                        if kind == 5:
                            return
            except Exception as error:
                failure.append(error)

        worker = threading.Thread(target=handle, daemon=True)
        worker.start()
        completed = []
        try:
            count = send_job("127.0.0.1", server.getsockname()[1], io.BytesIO(encoded), completed.append)
        except RuntimeError as error:
            assert disconnect and "unknown" in str(error)
        else:
            assert not disconnect and count == 100
        worker.join(timeout=6)
        assert not worker.is_alive() and not failure, failure
        if disconnect:
            assert received == [(1, 0), (2, 1), (3, 1)] and not completed
        else:
            assert received[-1] == (5, 100) and completed == list(range(1, 101))


def test_ipp(encoder):
    completed = []
    with socket.socket() as relay:
        relay.bind(("127.0.0.1", 0))
        relay.listen(1)
        relay.settimeout(5)

        def handle():
            client, _ = relay.accept()
            with client, client.makefile("rb") as source:
                client.settimeout(5)
                for item in iter(lambda: read_frame(source), None):
                    kind, job, page, block, _, _ = item
                    client.sendall(HEADER.pack(b"LBPS", 1, ACK, 0, job, page, block, 0, 0))
                    if kind == 5:
                        completed.append(page)
                        return

        relay_thread = threading.Thread(target=handle, daemon=True)
        relay_thread.start()
        service = Service("127.0.0.1", encoder, transport_port=relay.getsockname()[1])
        server = Server(("127.0.0.1", 0), service)
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            raster = white_urf(2, dpi=300, width=2480, height=3508)
            status, _ = ipp(server.server_address[1], 2, raster, 300)
            assert status == 0, status
            deadline = time.monotonic() + 15
            while time.monotonic() < deadline:
                with service.lock:
                    job = next(iter(service.jobs.values()))
                    if job["state"] >= 7:
                        break
                time.sleep(0.05)
            assert job["state"] == 9, job["message"]
            relay_thread.join(timeout=5)
            assert completed == [2]
        finally:
            server.shutdown()
            server.server_close()
            service.stop()
        print("LBP2900 service: IPP spooler -> native encoder -> simulated ESP passed")


def test_copies(encoder):
    with tempfile.TemporaryFile() as raster:
        raster.write(white_urf(2, dpi=300, width=1240, height=1748))
        raster.seek(0)
        encoded = subprocess.run([str(encoder), uuid.uuid4().hex, "2"],
                                 stdin=raster, capture_output=True, timeout=60, check=True)
    with io.BytesIO(encoded.stdout) as stream:
        frames = list(iter(lambda: read_frame(stream), None))
    assert [f[2] for f in frames if f[0] == 2] == [1, 2, 3, 4]
    assert frames[-1][0] == 5 and frames[-1][2] == 4


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("encoder", type=Path)
    args = parser.parse_args()
    raster = white_urf(100, dpi=300, width=1240, height=1748)
    encode = [str(args.encoder.resolve()), uuid.uuid4().hex]
    result = subprocess.run(encode, input=raster, capture_output=True, timeout=90, check=True)
    assert subprocess.run(encode, input=raster[:-100], capture_output=True, timeout=90).returncode != 0
    simulate(result.stdout, disconnect=False)
    simulate(result.stdout, disconnect=True)
    test_ipp(args.encoder.resolve())
    test_copies(args.encoder.resolve())
    print("LBP2900 service: 100-page raster and disconnect without replay passed")


if __name__ == "__main__":
    main()
