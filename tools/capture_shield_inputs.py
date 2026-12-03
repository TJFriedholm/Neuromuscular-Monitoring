"""Existing NO-STIM firmware only: gated scan shield -> adc_reset -> adc_inputs.

Never builds/flashes or sends pot, EMG, stimulation, or impedance commands.
"""
import argparse
from datetime import datetime, timezone
import json
import math
from pathlib import Path
import re
import sys
import time
import traceback

import serial
from esptool.reset import HardReset
from flash_bench_status import offline_identity, ROOT, BANNER, require
from live_bench_status import PlainText, EXPECTED_SHA


def transport_failure(text):
    return re.search(r'bus error|ESP_ERR_|Guru Meditation|Rebooting\.\.\.|bench stopped|'
                     r'(?:transaction|i2c)[^\n]*(?:failed|timeout|timed out)', text, re.I) is not None


def scan_addresses(text):
    require('bench>' in text, 'Shield scan did not finish at the console prompt')
    require('Shield bus (port 0, SDA GPIO28, SCL GPIO29), address-only scan:' in text,
            'Shield scan header missing or wrong bus')
    require(not transport_failure(text), 'Transport error in shield scan')
    found = re.findall(r'^\s*0x([0-9A-Fa-f]{2})\s+[^\n]+', text, re.M)
    require(len(found) == 2 and {int(value, 16) for value in found} == {0x2C, 0x40},
            'Shield scan did not complete with exactly 0x2C and 0x40; ADC commands withheld')
    return ['0x' + value.upper() for value in found]


def input_values(text):
    require(not transport_failure(text) and not re.search(r'failed|not ready|error|unrecognized', text, re.I),
            'ADC input command reported a failure')
    patterns = {
        'AVDD_V': r'^AVDD \(ISO_5V\)\s+([+-]?[\d.]+) V',
        **{f'AIN{i}_V': rf'^AIN{i}\s+([+-]?[\d.]+) V' for i in range(4)},
        'AIN0_minus_AIN1_V': r'^AIN0-AIN1\s+([+-]?[\d.]+) V',
        'shorted_V': r'^shorted\s+([+-]?[\d.]+) V',
    }
    values = {}
    for name, pattern in patterns.items():
        match = re.search(pattern, text, re.M)
        require(match is not None, 'Missing ADC input result: ' + name)
        values[name] = float(match.group(1))
        require(math.isfinite(values[name]), 'Non-finite ADC input result: ' + name)
    return values


def main(scan_only=False):
    identity = offline_identity()
    require(identity['sha256'] == EXPECTED_SHA, 'Expected NO-STIM image identity changed')
    stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')
    prefix = 'shield-scan-com5-' if scan_only else 'shield-inputs-com5-'
    folder = ROOT / 'validation/hardware' / (prefix + stamp)
    folder.mkdir(parents=True, exist_ok=False)
    # Mirror into the previous viewer's log when available, without owning a
    # second serial connection or changing the prior raw capture/results.
    mirror_path = None
    pointer = ROOT / 'validation/hardware/live-session.json'
    if pointer.exists():
        candidate = Path(json.loads(pointer.read_text(encoding='utf-8'))['log']).resolve()
        allowed = (ROOT / 'validation/hardware').resolve()
        if candidate.is_relative_to(allowed) and candidate.is_file():
            mirror_path = candidate
    report = dict(identity=identity, firmware_commands_sent=[], success=False,
                  port_released=True, rebuilt=False, reflashed=False, stage='startup', scan_only=scan_only)
    allowed_commands = ('scan shield',) if scan_only else ('scan shield', 'adc_reset', 'adc_inputs')
    link = None
    cleaner = PlainText()
    mirror = mirror_path.open('a', encoding='utf-8', newline='\n') if mirror_path else None
    try:
        with (folder / 'transcript.log').open('w', encoding='utf-8', newline='\n') as log, \
                (folder / 'serial.raw').open('wb') as raw:
            def emit(text):
                log.write(text)
                log.flush()
                if mirror:
                    mirror.write(text)
                    mirror.flush()
                sys.stdout.write(text)
                sys.stdout.flush()

            def receive_prompt(seconds):
                data = bytearray()
                deadline = time.monotonic() + seconds
                while time.monotonic() < deadline:
                    chunk = link.read(max(1, min(link.in_waiting, 4096)))
                    if chunk:
                        raw.write(chunk)
                        raw.flush()
                        data.extend(chunk)
                        emit(cleaner.feed(chunk))
                        require(b'STIMULATING BUILD' not in data, 'Unexpected stimulating banner; stopped')
                        if b'bench>' in data:
                            return bytes(data).decode('utf-8', errors='replace').replace('\r', '')
                raise RuntimeError('Timed out before prompt; no further command sent')

            def command(name, seconds):
                require(name in allowed_commands, 'Command outside allowlist')
                emit('\nTX: ' + name + '\n')
                link.write((name + '\r').encode('ascii'))
                link.flush()
                report['firmware_commands_sent'].append(name)
                response = receive_prompt(seconds)
                report.setdefault('responses', {})[name] = response
                return response

            try:
                emit('\n=== GATED SHIELD/ADC CHECK ' + stamp + ' ===\n')
                emit('Existing firmware only. No build or flash. Allowlist: ' + ', '.join(allowed_commands) + '.\n')
                emit('Log: ' + str(folder / 'transcript.log') + '\n')
                link = serial.Serial(port=None, baudrate=115200, timeout=0.1, write_timeout=5)
                link.dtr = False
                link.rts = False
                link.port = 'COM5'
                link.open()
                report['port_released'] = False
                link.reset_input_buffer()
                emit('COM5 open; one reset for startup identity and VO4 confirmation.\n')
                HardReset(link)()
                startup = receive_prompt(30)
                report['startup'] = startup
                require(BANNER.decode() in startup and not transport_failure(startup),
                        'NO-STIM startup missing or startup transport/initialization failure')
                require('stim I/O bank (LDO VO4, 3300 mV): ESP_OK' in startup,
                        'VO4 initialization success not confirmed')
                hashes = re.findall(r'ELF file SHA256:\s*([0-9a-fA-F]{8,64})', startup)
                require(hashes and all(identity['elf_sha256'].startswith(value.lower()) for value in hashes)
                        and re.search(r'Project name:\s+nmt_bench', startup)
                        and re.search(r'ESP-IDF:\s+v5\.5\.5', startup), 'Runtime build identity uncertain')
                report['no_stim_confirmed'] = True
                report['vo4_init_confirmed'] = True
                report['stage'] = 'scan shield'
                scanned = command('scan shield', 20)
                if scan_only:
                    require('Shield bus (port 0, SDA GPIO28, SCL GPIO29), address-only scan:' in scanned,
                            'Wrong or missing shield scan header')
                    require(not transport_failure(scanned), 'Transport error in shield scan')
                    report['shield_addresses'] = ['0x' + value.upper() for value in
                        re.findall(r'^\s*0x([0-9A-Fa-f]{2})\s+[^\n]+', scanned, re.M)]
                    report['shield_scan_completed'] = True
                    report['shield_transport_errors_reported'] = False
                    emit('\nScan-only capture complete. No further command will be sent.\n')
                else:
                    report['shield_addresses'] = scan_addresses(scanned)
                    report['shield_scan_passed'] = True
                    emit('\nScan gate passed: exactly 0x2C and 0x40; no transport errors.\n')
                    report['stage'] = 'adc_reset'
                    reset = command('adc_reset', 10)
                    require(not transport_failure(reset) and
                            'ADC reset; registers read back at power-on values. ADC ready.' in reset,
                            'ADC reset did not pass; adc_inputs withheld')
                    report['adc_reset_passed'] = True
                    report['stage'] = 'adc_inputs'
                    inputs = command('adc_inputs', 15)
                    report['adc_inputs'] = input_values(inputs)
                    report['adc_inputs_passed'] = True
                report['stage'] = 'complete'
                report['success'] = True
            except BaseException as error:
                report['error'] = str(error)
                emit('\nSTOPPED at ' + report['stage'] + ': ' + str(error) + '\n')
                log.write(traceback.format_exc())
            finally:
                if link is not None:
                    link.close()
                    report['port_released'] = not link.is_open
                emit('\nCOM5 closed/released: ' + str(report['port_released']) + '\n')
                emit('Commands sent: ' + json.dumps(report['firmware_commands_sent']) + '\n')
                (folder / 'result.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    finally:
        if mirror:
            mirror.close()
    print('Saved transcript: ' + str(folder / 'transcript.log'), flush=True)
    return 0 if report['success'] else 1


if __name__ == '__main__':
    arguments = argparse.ArgumentParser(description=__doc__)
    arguments.add_argument('--scan-only', action='store_true', help='Allow only scan shield; never ADC commands')
    options = arguments.parse_args()
    raise SystemExit(main(scan_only=options.scan_only))
