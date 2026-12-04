# SPDX-License-Identifier: GPL-3.0-or-later
"""Loopback IPP spooler. Full conversion precedes ESP job acquisition."""
import argparse
import collections
import ipaddress
import io
import hashlib
import json
import os
from pathlib import Path
import queue
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import uuid
from urllib.request import urlopen
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from ipp_codec import attr, values, decode, text, raw, integer, reply, collection
from send_raster import send_job

MAX_BYTES = 256 * 1024 * 1024


def offline(message):
    return dict(online=False, can_print=False, state='offline', message=message,
                reasons=['connecting-to-device-error'])


def probe_device(host, http_port=80):
    with urlopen(f'http://{host}:{http_port}/api/lbp2900-service', timeout=2) as response:
        status = json.loads(response.read(8192))
    if status.get('protocol') != 1 or not status.get('printer_connected'):
        return offline('Canon LBP2900 Service Edition is unavailable')
    return dict(online=True, can_print=True, state='ready', message='Canon LBP2900 ready',
                reasons=['none'])

MEDIA_SIZES = [(21000,29700),(21590,27940),(14800,21000),(10500,14800)]
MEDIA = ['iso_a4_210x297mm', 'na_letter_8.5x11in', 'iso_a5_148x210mm', 'iso_a6_105x148mm']
URI = 'ipp://127.0.0.1:8633/ipp/print'
_print_lock = threading.Lock()


def emit(phase, **data):
    with _print_lock:
        print(json.dumps(dict(phase=phase, **data), ensure_ascii=False), flush=True)


class IppError(Exception):
    def __init__(self, status, message):
        self.status, self.message = status, message


class Service:
    def __init__(self, host, renderer, monitor=False, poll_interval=3, status_port=80, transport_port=9163):
        self.host, self.renderer = host, str(renderer)
        self.root = Path(tempfile.mkdtemp(prefix='lbp2900-service-spool-'))
        self.jobs = collections.OrderedDict()
        self.lock = threading.RLock()
        self.pending = queue.Queue(maxsize=2)
        self.replies = collections.OrderedDict()
        self.request_lock = threading.Lock()
        self.next_id = 0
        self.shutdown = threading.Event()
        self.active = None
        self.device = dict(online=not monitor,can_print=not monitor,state='checking' if monitor else 'ready',message='Checking ESP and USB printer' if monitor else 'Ready',reasons=['connecting-to-device-error'] if monitor else ['none'])
        self.device_changed = threading.Event()
        self.monitor_enabled = monitor
        self.poll_interval = poll_interval
        self.status_port = status_port
        self.transport_port = transport_port
        self.monitor_thread = threading.Thread(target=self.watch_device, daemon=True)
        if monitor:
            self.monitor_thread.start()
        self.thread = threading.Thread(target=self.process, daemon=True)
        self.thread.start()

    def update_device(self, device):
        with self.lock:
            changed = device != self.device
            self.device = device
        self.device_changed.set()
        if changed:
            emit('device-status',device=device,message=device['message'])

    def watch_device(self):
        failures=0
        while not self.shutdown.is_set():
            with self.lock:
                sending=self.active is not None and self.active['connection'] is not None
            if not sending:
                try:
                    device=probe_device(self.host,http_port=self.status_port) if self.host else offline('Configure the ESP IP address in LBP2900 Service')
                    failures=0
                    self.update_device(device)
                except Exception:
                    failures+=1
                    if failures>=2 or not self.device['online']:
                        self.update_device(offline('Offline: cannot reach ESP; check Wi-Fi, ESP power and IP address'))
            self.shutdown.wait(self.poll_interval)

    def wait_for_device(self,j):
        waiting=False
        while not self.device['can_print']:
            if self.shutdown.is_set() or j['cancel'].is_set():
                raise InterruptedError('Canceled while waiting for printer; no USB data sent')
            if not waiting:
                with self.lock:
                    j['state'],j['reason'],j['message']=4,'printer-stopped',self.device['message']
                emit('waiting-device',job=j['id'],message=j['message'])
                waiting=True
            self.device_changed.wait(.5)
            self.device_changed.clear()
        with self.lock:
            if self.shutdown.is_set() or j['cancel'].is_set():
                raise InterruptedError('Canceled before USB data transfer')
            j['state'],j['reason'],j['message']=5,'job-printing','Sending compressed data to ESP'

    def validate(self, a, document=False):
        if document and text(a, 'document-format', 'image/pwg-raster') not in ('image/pwg-raster', 'image/urf'):
            raise IppError(0x040a, 'Only PWG raster and URF are supported')
        if text(a, 'compression', 'none') != 'none':
            raise IppError(0x040f, 'Compression must be none')
        if integer(a, 'copies', 1) != 1 or text(a, 'sides', 'one-sided') != 'one-sided':
            raise IppError(0x040b, 'One copy, simplex only')
        named_media = text(a, 'media', '')
        matched = None
        col = raw(a, 'media-col')
        if col is not None:
            if not isinstance(col, dict):
                raise IppError(0x040b, 'Invalid media collection')
            size = raw(col, 'media-size')
            if size is not None:
                if not isinstance(size, dict):
                    raise IppError(0x040b, 'Invalid media-size collection')
                x, y = integer(size, 'x-dimension'), integer(size, 'y-dimension')
                # PDF dimensions and Windows forms can round differently when
                # converting points/inches/pixels to 1/100 mm. Limit acceptance
                # to 0.5 mm around a supported physical sheet, never arbitrary sizes.
                matched = next((i for i, (w, h) in enumerate(MEDIA_SIZES)
                                if abs(x-w) <= 50 and abs(y-h) <= 50), None)
                if matched is None:
                    raise IppError(0x040b, f'Unsupported media dimensions: {x/100:.2f} x {y/100:.2f} mm ({x}, {y}); choose A4, Letter, A5 or A6 portrait')
                if (x, y) != MEDIA_SIZES[matched]:
                    emit('media-normalized', requested_mm=[x/100,y/100], media=MEDIA[matched],
                         message=f'Paper {x/100:.2f} x {y/100:.2f} mm matched to {MEDIA[matched]}')
            if (matched is None and text(col, 'media-size-name', MEDIA[0]) not in MEDIA) or text(col, 'media-type', 'stationery') != 'stationery':
                raise IppError(0x040b, 'Unsupported paper type')
            for edge in ('left','right','top','bottom'):
                if integer(col, f'media-{edge}-margin', 407) < 407:
                    raise IppError(0x040b, 'Borderless printing unsupported')
        if named_media and named_media not in MEDIA and matched is None:
            raise IppError(0x040b, f'Unsupported paper name: {named_media}')
        resolution = raw(a, 'printer-resolution')
        if resolution is not None and resolution not in (struct.pack('!iiB', d, d, 3) for d in (300, 600)):
            raise IppError(0x040b, 'Use 300 or 600 dpi')
        if text(a, 'print-color-mode', 'monochrome') not in ('monochrome', 'auto'):
            raise IppError(0x040b, 'Monochrome only')

    def new_job(self, a):
        with self.lock:
            if sum(j['state'] < 7 for j in self.jobs.values()) >= 3:
                raise IppError(0x0507, 'Print queue full')
            while len(self.jobs) >= 32:
                terminal = next((i for i, j in self.jobs.items() if j['state'] >= 7), None)
                if terminal is None:
                    raise IppError(0x0507, 'Queue full')
                self.jobs.pop(terminal)
            self.next_id += 1
            j = dict(id=self.next_id, name=text(a, 'job-name', 'Windows document')[:128], state=4,
                     reason='job-data-insufficient', message='Waiting for document', cancel=threading.Event(),
                     connection=None, process=None, submitted=False, created=time.monotonic())
            self.jobs[j['id']] = j
            return j

    def find(self, a):
        i = integer(a, 'job-id')
        if not i:
            try:
                i = int(text(a, 'job-uri').rsplit('/', 1)[-1])
            except ValueError:
                pass
        with self.lock:
            if i not in self.jobs:
                raise IppError(0x0406, 'Job not found')
            return self.jobs[i]

    def cancel(self, j):
        with self.lock:
            if j['state'] >= 7:
                return
            j['cancel'].set()
            j['state'], j['reason'], j['message'] = 7, 'job-canceled-by-user', 'Canceled; check paper before resubmitting'
            if j['process']:
                try:
                    j['process'].terminate()
                except OSError:
                    pass
            if j['connection']:
                try:
                    j['connection'].shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        emit('canceled', job=j['id'], message=j['message'])

    def submit(self, j, source):
        with self.lock:
            if j['state'] >= 7 or j['submitted']:
                raise IppError(0x0405, 'Job already submitted/canceled; no automatic replay')
            path = self.root / f"{j['id']}.raster"
            if isinstance(source, Path):
                os.replace(source,path)
            else:
                with path.open('wb') as out:
                    shutil.copyfileobj(source, out, 65536)
            j['submitted'] = True
            j['state'], j['reason'], j['message'] = 3, 'none', 'Spooling complete'
            try:
                self.pending.put_nowait(j)
            except queue.Full:
                path.unlink(missing_ok=True)
                j['state'] = 8
                raise IppError(0x0507, 'Queue full')
        emit('spooled', job=j['id'], message='Document received completely; rendering on PC')

    def process(self):
        while not self.shutdown.is_set():
            try:
                j = self.pending.get(timeout=0.25)
            except queue.Empty:
                # Expire Create-Job sessions that never sent a document.
                with self.lock:
                    for job in self.jobs.values():
                        if job['state'] == 4 and time.monotonic() - job['created'] > 120:
                            self.cancel(job)
                continue
            inp, out = self.root / f"{j['id']}.raster", self.root / f"{j['id']}.lbps"
            self.active = j
            try:
                if j['cancel'].is_set():
                    continue
                with self.lock:
                    j['state'], j['reason'], j['message'] = 5, 'job-transforming', 'Rendering on PC'
                    render_started = time.monotonic()
                    emit('rendering', job=j['id'])
                    with inp.open('rb') as source, out.open('wb') as target:
                        j['process'] = subprocess.Popen([self.renderer, uuid.uuid4().hex],
                            stdin=source, stdout=target, stderr=subprocess.PIPE,
                            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
                _, stderr = j['process'].communicate(timeout=300)
                if j['cancel'].is_set():
                    raise InterruptedError('Canceled')
                if j['process'].returncode:
                    raise ValueError(stderr.decode(errors='replace')[-1000:] or 'Raster conversion failed')
                emit('rendered', job=j['id'], bytes=out.stat().st_size, raster_bytes=inp.stat().st_size,
                     render_ms=round((time.monotonic()-render_started)*1000))
                self.wait_for_device(j)

                def connection(sock):
                    with self.lock:
                        j['connection'] = sock
                        if sock and j['cancel'].is_set():
                            sock.shutdown(socket.SHUT_RDWR)

                def progress(page):
                    emit('sending', job=j['id'], page=page, message=f'Page {page} accepted by ESP')

                send_started = time.monotonic()
                with out.open('rb') as spool:
                    count = send_job(self.host, self.transport_port, spool, progress, connection=connection,
                                     canceled=j['cancel'].is_set)
                with self.lock:
                    if not j['cancel'].is_set():
                        j['state'], j['reason'], j['message'] = 9, 'job-completed-successfully', 'CAPT job completed'
                        emit('usb-delivered', job=j['id'], pages=count,
                             send_ms=round((time.monotonic()-send_started)*1000),
                             message=j['message'])
            except Exception as e:
                with self.lock:
                    if j['process'] and j['process'].poll() is None:
                        j['process'].kill()
                        j['process'].communicate()
                    if not j['cancel'].is_set():
                        j['state'], j['reason'], j['message'] = 8, 'aborted-by-system', str(e)
                        emit('failed', job=j['id'], message=str(e))
            finally:
                j['connection'], j['process'] = None, None
                for path in (inp, out, Path(str(out) + '.tmp')):
                    path.unlink(missing_ok=True)
                self.active = None
                self.pending.task_done()

    def stop(self):
        self.shutdown.set()
        for j in list(self.jobs.values()):
            self.cancel(j)
        self.device_changed.set()
        self.thread.join(timeout=35)
        if self.monitor_enabled:
            self.monitor_thread.join(timeout=4)
        if not self.thread.is_alive():
            shutil.rmtree(self.root, ignore_errors=True)

    def job_attrs(self, j):
        return b'\x02' + attr(0x21, 'job-id', j['id']) + attr(0x45, 'job-uri', URI + '/jobs/' + str(j['id'])) + attr(0x45, 'job-printer-uri', URI) + attr(0x42, 'job-name', j['name']) + attr(0x23, 'job-state', j['state']) + attr(0x44, 'job-state-reasons', j['reason']) + attr(0x41, 'job-state-message', j['message'])

    def printer_attrs(self):
        with self.lock:
            count = sum(j['state'] < 7 for j in self.jobs.values())
        device=self.device.copy()
        state=5 if not device['online'] or device['state']=='error' else 4 if count or device['state']=='busy' else 3
        d = b'\x04'
        for tag, name, value in [(0x45, 'printer-uri-supported', URI), (0x42, 'printer-name', 'Canon LBP2900 Service - Viet Phuong'),
              (0x41, 'printer-info', 'LBP2900 Service - Windows rendering and ESP USB transport'), (0x41, 'printer-make-and-model', 'Canon LBP2900 Service - Viet Phuong'),
              (0x45, 'printer-uuid', 'urn:uuid:13cf9f52-e673-43ac-9c2f-3293ca665c17'),
              (0x23, 'printer-state', state), (0x41, 'printer-state-message', device['message']),
              (0x22, 'printer-is-accepting-jobs', bool(self.host) and count < 3), (0x21, 'queued-job-count', count),
              (0x22, 'color-supported', False), (0x44, 'sides-default', 'one-sided'), (0x44, 'sides-supported', 'one-sided'),
              (0x44, 'print-color-mode-default', 'monochrome'), (0x44, 'print-color-mode-supported', 'monochrome'),
              (0x44, 'media-default', MEDIA[0]), (0x49, 'document-format-default', 'image/pwg-raster'),
              (0x44, 'compression-supported', 'none'), (0x21, 'copies-default', 1),
              (0x33, 'copies-supported', struct.pack('!ii', 1, 1)), (0x44, 'uri-authentication-supported', 'none'),
              (0x44, 'uri-security-supported', 'none'), (0x22, 'multiple-document-jobs-supported', False),
              (0x21, 'multiple-operation-time-out', 120), (0x44, 'multiple-operation-time-out-action', 'abort-job'),
              (0x21, 'printer-up-time', int(time.monotonic())), (0x47, 'charset-configured', 'utf-8'),
              (0x47, 'charset-supported', 'utf-8'), (0x48, 'natural-language-configured', 'en'),
              (0x48, 'generated-natural-language-supported', 'en'),
              (0x32, 'printer-resolution-default', struct.pack('!iiB', 300, 300, 3)),
              (0x44, 'pwg-raster-document-sheet-back', 'normal'), (0x44, 'pwg-raster-document-type-supported', 'sgray_8')]:
            d += attr(tag, name, value)
        d += values(0x44,'printer-state-reasons',device['reasons'])
        def media_col(name, index):
            w,h = MEDIA_SIZES[index]
            return collection(name, [('media-size', 0x34, [('x-dimension',0x21,w),('y-dimension',0x21,h)]),
                ('media-size-name',0x44,MEDIA[index]),('media-type',0x44,'stationery'),('media-source',0x44,'auto')]
                + [(f'media-{edge}-margin',0x21,407) for edge in ('left','right','top','bottom')])
        for name in ('media-col-database','media-col-ready'):
            d += b''.join(media_col(name if i == 0 else '', i) for i in range(len(MEDIA)))
        d += media_col('media-col-default',0)
        d += values(0x44,'media-col-supported',['media-size','media-size-name','media-type','media-source','media-left-margin','media-right-margin','media-top-margin','media-bottom-margin'])
        for edge in ('left','right','top','bottom'):
            d += attr(0x21,f'media-{edge}-margin-supported',407)
        d += attr(0x44,'media-source-supported','auto') + attr(0x44,'media-type-supported','stationery')
        d += values(0x23, 'operations-supported' , [2, 4, 5, 6, 8, 9, 10, 11])
        d += values(0x44, 'ipp-versions-supported', ['1.1', '2.0'])
        d += values(0x49, 'document-format-supported', ['image/pwg-raster', 'image/urf'])
        d += values(0x44, 'media-supported', MEDIA)
        d += values(0x32, 'printer-resolution-supported', [struct.pack('!iiB', d, d, 3) for d in (300, 600)])
        d += values(0x32, 'pwg-raster-document-resolution-supported', [struct.pack('!iiB', d, d, 3) for d in (300, 600)])
        d += values(0x44, 'urf-supported', ['V1.4', 'CP1', 'W8', 'RS300-600', 'DM1'])
        d += values(0x44, 'job-creation-attributes-supported', ['job-name', 'copies', 'media', 'media-col', 'sides', 'printer-resolution', 'print-color-mode'])
        return d

    def handle(self, body):
        # Request-id and document bytes are not identities for a new IPP job:
        # Windows can reuse both when the user prints the same document again.
        # Only Send-Document has an explicit job-id and can be deduplicated.
        prefix=body.read(4)
        body.seek(0)
        op=struct.unpack('!H',prefix[2:4])[0]
        if op != 6:
            return self.dispatch(body)
        digest = hashlib.sha256()
        for block in iter(lambda: body.read(65536), b''):
            digest.update(block)
        body.seek(0)
        key = digest.digest()
        with self.request_lock:
            if key in self.replies:
                return self.replies[key]
            result = self.dispatch(body)
            # Cache only successful sends for this explicit job. Errors may be
            # transient; retaining them would prevent a valid later submission.
            if result[2:4] == b'\x00\x00':
                self.replies[key] = result
                while len(self.replies) > 32:
                    self.replies.popitem(last=False)
            return result

    def handle_received(self,spool):
        op,request,a=spool.parsed
        if op!=6:return self.dispatch_parsed(op,request,a,spool.path)
        key=spool.digest.digest()
        with self.request_lock:
            if key in self.replies:return self.replies[key]
            result=self.dispatch_parsed(op,request,a,spool.path)
            if result[2:4]==b'\0\0':
                self.replies[key]=result
                while len(self.replies)>32:self.replies.popitem(last=False)
            return result

    def dispatch(self, body):
        op, request, a = decode(body)
        return self.dispatch_parsed(op,request,a,body)

    def dispatch_parsed(self,op,request,a,body):
        try:
            if op == 11:
                return reply(request, groups=self.printer_attrs())
            if op == 4:
                self.validate(a, True)
                return reply(request)
            if op in (2, 5):
                if not self.host:raise IppError(0x0506, 'Configure the ESP IP address before printing')
                self.validate(a, op == 2)
                j = self.new_job(a)
                if op == 2:
                    try:
                        self.submit(j, body)
                    except Exception:
                        self.cancel(j)
                        raise
                return reply(request, groups=self.job_attrs(j))
            if op == 6:
                self.validate(a, True)
                if raw(a, 'last-document') != b'\x01':
                    raise IppError(0x040b, 'Exactly one final document required')
                j = self.find(a)
                self.submit(j, body)
                return reply(request, groups=self.job_attrs(j))
            if op in (8, 9):
                j = self.find(a)
                if op == 8:
                    self.cancel(j)
                return reply(request, groups=self.job_attrs(j))
            if op == 10:
                which = text(a, 'which-jobs', 'not-completed')
                with self.lock:
                    jobs = list(self.jobs.values())
                jobs = [j for j in jobs if which == 'all' or (j['state'] >= 7) == (which == 'completed')]
                return reply(request, groups=b''.join(self.job_attrs(j) for j in jobs))
            raise IppError(0x0501, 'Operation not supported')
        except IppError as e:
            emit('ipp-error', message=e.message, operation=f'0x{op:04x}', job=integer(a, 'job-id'))
            return reply(request, e.status)


class BodySpool:
    """Parse only bounded IPP attributes in memory; write document to disk once.
    Ownership passes to the job only AFTER the entire HTTP body is validated.
    """
    def __init__(self,root):
        fd,name=tempfile.mkstemp(prefix='upload-',dir=root)
        self.path=Path(name);self.file=os.fdopen(fd,'wb');self.prefix=bytearray()
        self.parsed=None;self.digest=hashlib.sha256();self.total=0
        self.started=time.monotonic();self.last_notice=0
    def write(self,data):
        self.total+=len(data)
        # Send-Document retries retain the same full-body fingerprint, without a disk reread.
        if self.parsed is None or self.parsed[0]==6:self.digest.update(data)
        if self.parsed is None:
            self.prefix.extend(data)
            stream=io.BytesIO(self.prefix)
            try:parsed=decode(stream)
            except ValueError:
                if len(self.prefix)>65536:raise
                return
            self.parsed=parsed
            self.file.write(self.prefix[stream.tell():]);self.prefix.clear()
        else:self.file.write(data)
        if self.parsed[0] in (2,6):
            now=time.monotonic()
            if now-self.last_notice>=1:
                self.last_notice=now
                emit('receiving',bytes=self.total,elapsed_ms=round((now-self.started)*1000),message=f'Receiving document from Windows: {self.total/1048576:.1f} MiB')
    def finish(self):
        if self.parsed is None:decode(io.BytesIO(self.prefix));raise ValueError('Missing IPP attributes')
        self.file.close()
    def close(self):
        self.file.close();self.path.unlink(missing_ok=True)


class Server(ThreadingHTTPServer):
    daemon_threads = True
    block_on_close = False
    def __init__(self, addr, service):
        self.service = service
        self.slots = threading.BoundedSemaphore(4)
        super().__init__(addr, Handler)
    def process_request(self, sock, addr):
        if not self.slots.acquire(blocking=False):
            sock.close()
            return
        try:
            super().process_request(sock, addr)
        except Exception:
            self.slots.release()
            raise
    def process_request_thread(self, sock, addr):
        try:
            super().process_request_thread(sock, addr)
        finally:
            self.slots.release()


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *args):
        pass
    def setup(self):
        super().setup()
        self.connection.settimeout(30)
    def handle_expect_100(self):
        if not re.fullmatch(r'/ipp/print(?:/jobs/[0-9]+)?', self.path):
            self.send_error(404)
            return False
        return super().handle_expect_100()
    def do_POST(self):
        if not re.fullmatch(r'/ipp/print(?:/jobs/[0-9]+)?', self.path) or self.headers.get_content_type() != 'application/ipp':
            self.send_error(404)
            return
        try:
            # The document is written once; no whole-file hash reread or second copy.
            spool=BodySpool(self.server.service.root)
            try:
                self.read_body(spool)
                spool.finish()
                received=time.monotonic()
                result=self.server.service.handle_received(spool)
                if spool.parsed[0] in (2,6):
                    emit('receive-timing',bytes=spool.total,receive_ms=round((received-spool.started)*1000),handoff_ms=round((time.monotonic()-received)*1000),message='Complete HTTP document received and handed to PC renderer')
            finally:spool.close()
            self.send_response(200)
            self.send_header('Content-Type', 'application/ipp')
            self.send_header('Content-Length', str(len(result)))
            self.end_headers()
            self.wfile.write(result)
        except (ValueError, UnicodeError, struct.error) as e:
            self.close_connection = True
            self.send_error(400, 'Invalid IPP/HTTP request')
            emit('upload-error', message=str(e))
        except (OSError, TimeoutError):
            self.close_connection = True
            emit('upload-error', message='Upload interrupted; nothing forwarded to ESP')
    def read_body(self, out):
        total = 0
        def copy(n):
            nonlocal total
            if n < 0 or total + n > MAX_BYTES:
                raise ValueError('Upload too large')
            remaining = n
            while remaining:
                b = self.rfile.read(min(65536, remaining))
                if not b:
                    raise ValueError('Truncated HTTP body')
                out.write(b)
                remaining -= len(b)
            total += n
        transfer = self.headers.get_all('Transfer-Encoding', [])
        lengths = self.headers.get_all('Content-Length', [])
        if transfer:
            if len(transfer) != 1 or transfer[0].lower() != 'chunked' or lengths:
                raise ValueError('Ambiguous HTTP framing')
            for _ in range(1000000):
                line = self.rfile.readline(256)
                if not line.endswith(b'\r\n'):
                    raise ValueError('Invalid HTTP chunk')
                token = line[:-2].split(b';', 1)[0]
                if not token or any(c not in b'0123456789abcdefABCDEF' for c in token):
                    raise ValueError('Invalid chunk size')
                n = int(token, 16)
                if not n:
                    used = 0
                    while True:
                        trailer = self.rfile.readline(4096)
                        used += len(trailer)
                        if not trailer.endswith(b'\r\n') or used > 16384:
                            raise ValueError('Invalid HTTP trailer')
                        if trailer == b'\r\n':
                            return
                copy(n)
                if self.rfile.read(2) != b'\r\n':
                    raise ValueError('Invalid chunk ending')
            raise ValueError('Too many HTTP chunks')
        if len(lengths) != 1 or not lengths[0].isdigit():
            raise ValueError('Content-Length required')
        copy(int(lengths[0]))


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--esp', default='')
    p.add_argument('--port', type=int, default=8633)
    p.add_argument('--renderer')
    p.add_argument('--esp-status-port',type=int,default=80)
    args = p.parse_args()
    if args.esp:ipaddress.IPv4Address(args.esp)
    if not 1<=args.esp_status_port<=65535:
        raise SystemExit("Invalid ESP status port")
    base = Path(getattr(sys, '_MEIPASS', Path(__file__).resolve().parent))
    renderer = args.renderer or base / ('lbp2900-raster.exe' if os.name == 'nt' else 'lbp2900-raster')
    if not Path(renderer).is_file():
        raise SystemExit('lbp2900-raster executable missing')
    service = Service(args.esp, renderer, monitor=True,status_port=args.esp_status_port)
    server = Server(('127.0.0.1', args.port), service)
    def commands():
        for line in sys.stdin:
            command = line.strip()
            if command == 'cancel':
                if service.active:
                    service.cancel(service.active)
            elif command == 'stop':
                server.shutdown()
                return
        server.shutdown()
    threading.Thread(target=commands, daemon=True).start()
    emit('ready', message=(f'Local IPP service running; ESP target {service.host}:9163' if service.host else 'Local IPP service running; enter the ESP IP address to enable printing'), uri=URI, esp=service.host)
    try:
        server.serve_forever(poll_interval=0.2)
    finally:
        server.server_close()
        service.stop()


if __name__ == '__main__':
    main()
