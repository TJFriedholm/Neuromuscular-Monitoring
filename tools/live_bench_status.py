"""Wait for a log viewer, capture one COM5 boot, send only status, then close.

This capture path never invokes a flashing operation.
"""
import codecs
from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import re
import sys
import time
import traceback
import uuid

import serial
from esptool.reset import HardReset
from flash_bench_status import offline_identity, BANNER, ROOT, require

EXPECTED_SHA = "1f287a1996ca85799a3f336154cedda316d89d15999af4e86696ab180b55427b"


class PlainText:
    def __init__(self):
        self.decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
        self.escape = 0

    def feed(self, data):
        output = []
        for char in self.decoder.decode(data):
            if self.escape == 1:
                self.escape = 2 if char == '[' else 0
            elif self.escape == 2:
                if '@' <= char <= '~':
                    self.escape = 0
            elif char == '\x1b':
                self.escape = 1
            elif char != '\r':
                output.append(char)
        return ''.join(output)


def main():
    identity = offline_identity()
    require(identity['sha256'] == EXPECTED_SHA, 'Expected NO-STIM image changed; stopping')
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    folder = ROOT / 'validation/hardware' / ('live-boot-com5-' + stamp)
    folder.mkdir(parents=True, exist_ok=False)
    log_path, ready_path = folder / 'live.log', folder / 'viewer.ready'
    token = uuid.uuid4().hex
    deadline = datetime.now(timezone.utc) + timedelta(minutes=10)
    session = dict(log=str(log_path), ready=str(ready_path), token=token,
                   viewer_deadline_utc=deadline.isoformat(), folder=str(folder))
    result = dict(identity=identity, firmware_commands_sent=[], success=False,
                  port_opened=False, port_released=True, flash_performed=False,
                  viewer_connected=False, reset_performed=False)
    link = None
    cleaner = PlainText()
    with log_path.open('w', encoding='utf-8', newline='\n') as log, (folder / 'serial.raw').open('wb') as raw:
        def emit(text):
            log.write(text)
            log.flush()
            sys.stdout.write(text)
            sys.stdout.flush()

        def receive_until(seconds, predicate):
            data = bytearray()
            expires = time.monotonic() + seconds
            while time.monotonic() < expires:
                chunk = link.read(max(1, min(link.in_waiting, 4096)))
                if not chunk:
                    continue
                raw.write(chunk)
                raw.flush()
                data.extend(chunk)
                emit(cleaner.feed(chunk))
                require(not any(bad in data for bad in (b'STIMULATING BUILD', b'bench stopped',
                            b'Guru Meditation', b'Rebooting...')), 'Unexpected runtime mode/failure; stopped')
                if predicate(bytes(data)):
                    return bytes(data)
            raise RuntimeError('Capture timed out; no further firmware command sent')

        try:
            emit('LIVE NO-STIM boot capture prepared. No reflash.\n')
            emit('Waiting for your viewer; COM5 has not been opened.\n')
            emit('Keep the PCB DC supply disconnected. Only status will be sent.\n')
            (ROOT / 'validation/hardware/live-session.json').write_text(json.dumps(session, indent=2)+'\n', encoding='utf-8')
            while datetime.now(timezone.utc) < deadline:
                if ready_path.exists() and ready_path.read_text(encoding='utf-8-sig') == token:
                    result['viewer_connected'] = True
                    break
                time.sleep(0.25)
            require(result['viewer_connected'], 'Viewer wait expired; COM5 was never opened')
            emit('\nViewer connected. Boot capture starts in 5 seconds...\n')
            time.sleep(5)
            link = serial.Serial(port=None, baudrate=115200, timeout=0.1, write_timeout=5)
            link.dtr = False
            link.rts = False
            link.port = 'COM5'
            link.open()
            result['port_opened'] = True
            result['port_released'] = False
            link.reset_input_buffer()
            emit('COM5 open at 115200. Resetting once to capture boot.\n')
            HardReset(link)()
            result['reset_performed'] = True
            startup = receive_until(30, lambda data: BANNER in data and b'bench>' in data)
            text = startup.decode('utf-8', errors='replace')
            hashes = re.findall(r'ELF file SHA256:\s*([0-9a-fA-F]{8,64})', text)
            require(hashes and all(identity['elf_sha256'].startswith(h.lower()) for h in hashes),
                    'Runtime ELF not confirmed; status withheld')
            require(re.search(r'Project name:\s+nmt_bench', text) and
                    re.search(r'ESP-IDF:\s+v5\.5\.5', text), 'Runtime project/SDK uncertain; status withheld')
            result['no_stim_banner_confirmed'] = True
            emit('\nExpected NO-STIM build confirmed. Sending only: status\n')
            link.write(b'status\r')
            link.flush()
            result['firmware_commands_sent'].append('status')
            response = receive_until(15, lambda data: b'mode: NO-STIM bench build.' in data
                and b'ADC: not reset yet' in data and b'EMG: stopped' in data and b'bench>' in data)
            require(b'no pulse generator linked.' in response, 'Unexpected status response')
            result['status_confirmed'] = True
            result['success'] = True
        except BaseException as error:
            result['error'] = str(error)
            emit('\nSTOPPED: '+str(error)+'\n')
            traceback.print_exc()
        finally:
            if link is not None:
                link.close()
                result['port_released'] = not link.is_open
            emit('\nCapture finished. COM5 closed/released: '+str(result['port_released'])+'\n')
            emit('The viewer reads this file only; press Ctrl+C to stop viewing.\n')
            (folder / 'result.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')
    return 0 if result['success'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
