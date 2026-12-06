"""Offline bench preparation and explicit, bounded serial evidence capture.

No port is imported/opened except by `capture`. No reset, retry, scan, ADC reset,
pot command, acquisition, export, flash or automatic instrument control. The
capture command is for separately authorized, reviewed dummy-load sessions.
"""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import sys
import time

CODE_CAP = 89  # must equal shield::kBenchMaxPulseCode (ADR-0022)
ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def save(path, obj):
    path = Path(path)
    with path.open('x', encoding='utf8', newline='\n') as stream:
        json.dump(obj, stream, indent=2, allow_nan=False)
        stream.write('\n'); stream.flush(); os.fsync(stream.fileno())


def number(value, name, low=0, high=math.inf, positive=False):
    if isinstance(value, bool) or not isinstance(value, (float, int)) or not math.isfinite(value):
        raise ValueError(f'{name}: finite numeric measurement required')
    if not low <= value <= high or (positive and value == 0):
        raise ValueError(f'{name}: out of range')
    return value


def integer(value, name, low, high):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f'{name}: integer {low}..{high} required')
    return value


def token(value, name):
    if not isinstance(value, str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', value):
        raise ValueError(f'{name}: nonempty identifier required')
    return value


def full_hash(value):
    if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{64}', value):
        raise ValueError('full lowercase SHA-256 required')
    return value


def load_calibration(path):
    path = Path(path)
    data = json.loads(path.read_text(encoding='utf8'))
    if not isinstance(data,dict) or data.get('schema') != 1 or data.get('purpose') != 'current_setting_calibration':
        raise ValueError('not current-setting calibration observations')
    if data.get('approved_for_current_setting') is not True:
        raise ValueError('measured observations require explicit review/approval')
    if not re.fullmatch('[0-9a-f]{12}', str(data.get('board_id', ''))):
        raise ValueError('board_id: actual base MAC (12 lowercase hex digits) required')
    for field in ('load_id', 'fixture_id', 'meter_id', 'voltage_instrument_id', 'reviewer'):
        token(data.get(field), field)
    for field in ('meter_accuracy_record', 'voltage_accuracy_record'):
        if not isinstance(data.get(field), str) or not data[field].strip():
            raise ValueError(f'{field} required')
    resistance = number(data.get('load_ohm'), 'load_ohm', positive=True)
    ru = number(data.get('resistance_uncertainty_ohm'), 'resistance_uncertainty_ohm', positive=True)
    if ru >= resistance: raise ValueError('resistance uncertainty exceeds resistance')
    width = integer(data.get('width_us'), 'width_us', 200, 300)
    observations = data.get('observations')
    if not isinstance(observations, list) or not 2 <= len(observations) <= 22:
        raise ValueError(f'2..22 measured points required; code cap is {CODE_CAP}')
    points = []
    for row in observations:
        if not isinstance(row,dict):raise ValueError('observation must be an object')
        code = integer(row.get('code'), 'code', 0, CODE_CAP)
        volts = number(row.get('pulse_voltage_v'), 'pulse_voltage_v')
        vu = number(row.get('voltage_uncertainty_v'), 'voltage_uncertainty_v', positive=True)
        if not isinstance(row.get('evidence_file'),str) or not row['evidence_file']:
            raise ValueError('actual instrument evidence file required')
        evidence = path.parent / row['evidence_file']
        if not evidence.is_file() or digest(evidence) != full_hash(row.get('evidence_sha256')):
            raise ValueError('calibration raw instrument evidence missing/changed')
        ma = 1000 * volts / resistance
        number(ma, 'measured current', high=30)
        if points and (code <= points[-1][1] or ma <= points[-1][0]):
            raise ValueError('observations must strictly increase in code AND measured current')
        # Uncertainty is retained; this is not an accuracy pass or proof of
        # compliance. This table applies ONLY to this measured load/width.
        points.append((ma, code))
    return data, points, digest(path)


def resolve_current(points, ma):
    number(ma, 'requested current', high=30)
    for (lo, lc), (hi, hc) in zip(points, points[1:]):
        if lo <= ma <= hi:
            code = math.floor(lc + (ma-lo)/(hi-lo)*(hc-lc) + 0.5)
            if code <= CODE_CAP: return code
    raise ValueError('current unavailable: outside measured range (no extrapolation or cap increase)')


def compile_calibration(source, output):
    if source:
        data, points, sha = load_calibration(source)
    else:
        data, points, sha = {'board_id': '', 'load_id': '', 'width_us': 0}, [], 'UNAVAILABLE'
    rows = ','.join('{%.9ef,%d}' % (ma, code) for ma, code in points)
    text = ('// Generated from validated measured observations. Never edit.\n'
            '#pragma once\n#include "shield/amplitude_table.hpp"\nnamespace bench_cal {\n'
            f'inline constexpr char sha256[] = "{sha}";\n'
            f'inline constexpr char board_id[] = "{data["board_id"]}";\n'
            f'inline constexpr char load_id[] = "{data["load_id"]}";\n'
            f'inline constexpr unsigned width_us = {data["width_us"]};\n'
            f'inline shield::AmplitudeTable table() {{ return shield::AmplitudeTable(std::vector<shield::AmplitudePoint>{{{rows}}}); }}\n}}\n')
    out = Path(output)
    # Avoid rebuilding identical calibration headers; an invalid import above
    # exits before touching a previously generated header and CMake fails.
    if not out.exists() or out.read_text(encoding='utf8') != text:
        out.write_text(text, encoding='utf8')


def template():
    return dict(schema=1, purpose='current_setting_calibration', board_id='',
                fixture_id='', load_id='', load_ohm=None, resistance_uncertainty_ohm=None,
                meter_id='', meter_accuracy_record='', voltage_instrument_id='',
                voltage_accuracy_record='', width_us=250, reviewer='',
                approved_for_current_setting=False, observations=[])


def observe(path, code, volts, uncertainty, evidence):
    path, evidence = Path(path), Path(evidence)
    data = json.loads(path.read_text(encoding='utf8'))
    if data.get('purpose') != 'current_setting_calibration': raise ValueError('wrong purpose')
    integer(code, 'code', 0, CODE_CAP)
    number(volts, 'pulse voltage'); number(uncertainty, 'voltage uncertainty', positive=True)
    sha = digest(evidence)
    folder = path.parent / (path.stem + '-evidence'); folder.mkdir(exist_ok=True)
    copied = folder / (sha + '.raw')
    if not copied.exists():
        with copied.open('xb') as stream:
            stream.write(evidence.read_bytes()); stream.flush(); os.fsync(stream.fileno())
    if digest(copied) != sha: raise OSError('instrument evidence copy hash mismatch')
    data['approved_for_current_setting'] = False  # every edit invalidates approval
    data['observations'].append(dict(code=code, pulse_voltage_v=volts,
                                    voltage_uncertainty_v=uncertainty,
                                    evidence_file=copied.relative_to(path.parent).as_posix(),
                                    evidence_sha256=sha))
    # Preserve every earlier revision; never overwrite observation history.
    prior = path.with_name(path.name + '.' + digest(path) + '.history')
    if not prior.exists(): shutil.copyfile(path, prior)
    temp = path.with_name(path.name + '.new')
    save(temp, data); os.replace(temp, path)


def validate_plan(plan, calibration=None):
    if not isinstance(plan,dict) or plan.get('schema') != 1: raise ValueError('unknown plan schema')
    full_hash(plan.get('elf'))
    if plan.get('mode') != 'STIM_BENCH': raise ValueError('explicit STIM_BENCH mode required')
    if not re.fullmatch('[0-9a-f]{12}', str(plan.get('board_id', ''))): raise ValueError('actual board_id required')
    token(plan.get('fixture_id'), 'fixture_id'); token(plan.get('load_id'), 'load_id')
    resistance=number(plan.get('actual_load_ohm'), 'actual load', positive=True)
    ru=number(plan.get('actual_load_uncertainty_ohm'), 'load uncertainty', positive=True)
    if ru>=resistance:raise ValueError('load uncertainty exceeds resistance')
    for field in ('load_meter_id','waveform_instrument_id'):
        token(plan.get(field),field)
    for field in ('load_meter_accuracy_record','waveform_accuracy_record','waveform_setup_record'):
        if not isinstance(plan.get(field),str) or not plan[field].strip():raise ValueError(field+' required')
    integer(plan.get('width_us'), 'width', 200, 300)
    integer(plan.get('cycles'), 'cycles', 1, 30)
    first = integer(plan.get('first_run_id'), 'first run ID', 1, 2147483617)
    purpose, test = plan.get('purpose'), plan.get('test')
    if purpose == 'verification_trials':
        if test not in (12, 13, '16A', 17, 18): raise ValueError('unsupported verification test')
        if plan.get('kind') != 'ma': raise ValueError('verification requires measured current; raw code is not mA')
        wanted_action = 'pulse' if test in (12, 13) else 'train'
        if plan.get('action') != wanted_action: raise ValueError('incorrect bounded action for test')
        ma = plan.get('value'); number(ma, 'current', high=30)
        if test == 12 and ma not in (10, 20, 30): raise ValueError('Test 12 setting must be 10/20/30 mA')
        if test in (13, '16A', 17) and ma != 30: raise ValueError('this test requires 30 mA')
        nominal = plan.get('nominal_load_ohm')
        if test == 13:
            if nominal not in (500,1000,2000):raise ValueError('Test 13 load must be nominal 500/1000/2000 ohm')
        elif nominal != 1000:raise ValueError('this workflow requires nominal 1 kohm load')
        if test != 17 and plan['width_us'] != 250: raise ValueError('this plan uses 250 us')
        if test == 17 and plan['width_us'] not in (200, 250, 300): raise ValueError('Test 17 width setting')
        if calibration is None: raise ValueError('measured calibration required')
        data, points, sha = calibration
        if plan.get('calibration_sha256') != sha: raise ValueError('calibration identity mismatch')
        scope = [('board_id','board_id'),('fixture_id','fixture_id'),('width_us','width_us')]
        if test != 13:
            scope += [('load_id','load_id'),('actual_load_ohm','load_ohm')]
        # Test13 deliberately varies the test load while retaining ONE fixed
        # calibration mapping. It tests regulation; it does not assert that a
        # baseline calibration already proves regulation on those other loads.
        for a,b in scope:
            if plan[a] != data[b]: raise ValueError(f'calibration scope mismatch: {a}')
        resolve_current(points, ma)
    elif purpose in ('current_calibration_capture', 'impedance_characterization'):
        expected = 'pulse' if purpose == 'current_calibration_capture' else 'raw_imp'
        if test is not None or plan.get('kind') != 'code' or plan.get('action') != expected:
            raise ValueError('characterization must be raw code, with no verification test claim')
        integer(plan.get('value'), 'code', 0, CODE_CAP)
        if plan.get('calibration_sha256') != 'UNAVAILABLE':
            # Raw characterization may use a calibrated build, but must give its
            # exact digest. The raw value still NEVER becomes a current claim.
            full_hash(plan.get('calibration_sha256'))
    else: raise ValueError('unknown evidence purpose')
    number(plan.get('period_s'), 'period_s', low=15 if test == '16A' else 2, high=60)
    if test == '16A' and plan['period_s'] != 15:
        raise ValueError('Test 16A calls for a train every 15 seconds')
    if plan.get('fixture_confirmed_no_person') is not True:
        raise ValueError('reviewed fixture and no-person confirmation required')
    return first


def plan_template(purpose, test=None):
    if purpose == 'verification_trials' and test not in (12,13,'16A',17,18):
        raise ValueError('select implemented test 12, 13, 16A, 17 or 18')
    if purpose != 'verification_trials' and test is not None:
        raise ValueError('calibration/characterization is separate from verification trials')
    return dict(schema=1,purpose=purpose,test=test,elf=None,board_id='',mode='STIM_BENCH',
                calibration_sha256='UNAVAILABLE',fixture_id='',load_id='',actual_load_ohm=None,
                nominal_load_ohm=None,
                actual_load_uncertainty_ohm=None,load_meter_id='',load_meter_accuracy_record='',
                waveform_instrument_id='',waveform_accuracy_record='',waveform_setup_record='',
                width_us=250,cycles=(8 if test==17 else 30) if test else 1,
                first_run_id=None,kind='ma' if test else 'code',value=None,
                action=('pulse' if test in (12,13) else 'train') if test else
                       ('raw_imp' if purpose=='impedance_characterization' else 'pulse'),
                period_s=15 if test=='16A' else 2,fixture_confirmed_no_person=False)


def attach_instruments(session, files, calibration=None):
    """Seal independent, actual instrument exports. Does not infer readings or pass.

    The voltage/rail/timing measurement CSV and instrument accuracy records are
    supplied as files by the operator. No guessed SCPI dialect or device model.
    """
    session=Path(session)
    plan=json.loads((session/'plan.json').read_text())
    if not files:raise ValueError('actual instrument exports required')
    used_calibration=set()
    if plan['purpose']=='verification_trials':
        if calibration is None:raise ValueError('calibration provenance required')
        data,_,sha=calibration
        if sha!=plan['calibration_sha256']:raise ValueError('calibration mismatch')
        used_calibration={r['evidence_sha256'] for r in data['observations']}
    folder=session/'instruments';folder.mkdir(exist_ok=False)
    manifest=[]
    for i,path in enumerate(files):
        path=Path(path);sha=digest(path)
        if sha in used_calibration:raise ValueError('verification cannot reuse calibration observations')
        dest=folder/f'{i:03}-{path.name}'
        with dest.open('xb') as out:
            out.write(path.read_bytes());out.flush();os.fsync(out.fileno())
        if digest(dest)!=sha:raise OSError('independent instrument copy mismatch')
        manifest.append(dict(source=str(path.resolve()),file=dest.relative_to(session).as_posix(),sha256=sha))
    save(folder/'manifest.json',dict(purpose=plan['purpose'],files=manifest,
         formal_verification_pass=None,analysis='not_performed',
         note='Data sealed only; completeness, accuracy and acceptance require separate review.'))


def write_all(link, payload):
    view = memoryview(payload)
    while view:
        n = link.write(view)
        if not isinstance(n, int) or n <= 0 or n > len(view): raise OSError('incomplete serial write')
        view = view[n:]
    link.flush()  # response deadline begins after final byte/flush


class Capture:
    def __init__(self, link, output, clock=time.monotonic, sleep=time.sleep):
        self.link, self.output, self.clock, self.sleep = link, Path(output), clock, sleep
        self.pending = bytearray(); self.records = []

    def exchange(self, command, prefix, raw):
        # No retries: an ambiguous response may already have emitted a pulse.
        write_all(self.link, (command+'\n').encode('ascii'))
        deadline = self.clock() + 6
        while self.clock() < deadline:
            data = self.link.read(4096)
            if data:
                raw.write(data); raw.flush(); os.fsync(raw.fileno())
                self.pending.extend(data)
                if len(self.pending) > 65536: raise ValueError('overlong UART frame')
                while b'\n' in self.pending:
                    line, _, rest = self.pending.partition(b'\n'); self.pending = bytearray(rest)
                    line = line.replace(b'\r', b'')
                    if line.startswith(prefix): return json.loads(line[len(prefix):])
        raise TimeoutError('response timeout; unknown physical outcome; do not retry')

    def run(self, plan, calibration=None):
        first = validate_plan(plan, calibration)  # before connection/use
        self.output.mkdir(exist_ok=False)
        save(self.output/'plan.json', plan)
        result = dict(success=False, purpose=plan['purpose'], device_complete=False,
                      host_saved=False, trials=[], error=None, stimulation_outcome='not_started')
        start = self.clock()
        try:
            with (self.output/'uart.raw').open('xb') as raw, (self.output/'commands.jsonl').open('x',encoding='utf8') as tx:
                def exchange(command, prefix):
                    tx.write(json.dumps(dict(at_s=self.clock()-start,command=command))+'\n')
                    tx.flush(); os.fsync(tx.fileno()) # disk failure prevents NEXT command
                    return self.exchange(command, prefix, raw)
                identity = exchange(f'bench_identity {first}', b'BENCH_ID ')
                save(self.output/'identity.json', identity)
                for field in ('elf','board_id','mode','calibration_sha256'):
                    if identity.get(field) != plan[field]: raise ValueError('resident mismatch: '+field)
                if identity.get('challenge') != first or identity.get('schema') != 1 or identity.get('code_cap') != CODE_CAP or any(
                        identity.get(f) is not False for f in ('fault','output_enabled','emg_running')):
                    raise ValueError('resident not idle/healthy or unexpected cap/schema')
                if plan['action'] == 'raw_imp':
                    # ADC reset is an explicit separate operator prerequisite;
                    # no hidden commands here. Firmware rejects without it.
                    pass
                for trial in range(plan['cycles']):
                    if trial:
                        if self.clock()-next_start >= plan['period_s']:
                            raise TimeoutError('missed whole cycle period; no catch-up stimulation')
                        self.sleep(max(0, next_start-self.clock()))
                    next_start = self.clock()+plan['period_s']
                    run_id = first+trial
                    context = calibration[0]['load_id'] if plan['kind']=='ma' else 'raw'
                    command = f'bench_run {run_id} {plan["action"]} {context} {plan["kind"]} {plan["value"]} {plan["width_us"]}'
                    result['stimulation_outcome'] = 'command_sent_outcome_pending'
                    row = exchange(command, b'BENCH_RESULT ')
                    result['trials'].append(row)
                    save(self.output/f'trial-{trial+1:02}.json', row)
                    if row.get('schema') != 1 or row.get('run') != run_id or row.get('ok') is not True or row.get('cleanup') is not True:
                        raise ValueError('device failure/cleanup or mismatched response; no further cycles')
                    expected = 4 if plan['action']=='train' else 1
                    expected_code = (plan['value'] if plan['kind']=='code' else
                                     resolve_current(calibration[1],plan['value']))
                    if (row.get('fired') != expected or row.get('width_us') != plan['width_us'] or
                            row.get('code') != expected_code or row.get('fired_known') is not True or
                            row.get('raw_imp') != (plan['action']=='raw_imp')):
                        raise ValueError('incomplete operation; no further cycles')
                    result['stimulation_outcome'] = 'device_reports_cleanup_complete'
                result['device_complete'] = True
            # Protocol facts only. Independent instrument amplitudes, widths,
            # rail voltages and acceptance results are deliberately absent.
            columns=['run','ok','cleanup','fired','fired_known','code','width_us',
                     'start_us','end_us','raw_imp','base_code','pulsed_code','ohms','ohms_blocker']
            with (self.output/'device-trials.csv').open('x',newline='',encoding='utf8') as out:
                writer=csv.DictWriter(out,fieldnames=columns,extrasaction='ignore')
                writer.writeheader();writer.writerows(result['trials']);out.flush();os.fsync(out.fileno())
            result['evidence_sha256'] = {p.name:digest(p) for p in self.output.iterdir() if p.is_file()}
            # No fabricated scope voltage/timing or verification pass. UART
            # completion alone does not satisfy any electrical test.
            result['host_saved'] = True
            result['success'] = True
        except KeyboardInterrupt:
            result['error'] = 'cancelled; an already transmitted operation may have executed; do not retry'
        except Exception as exc:
            result['error'] = str(exc)
            # Per-trial JSON and raw bytes were saved before each next command.
            # A failed run remains inspectable even when CSV generation fails.
        finally:
            try: self.link.close()
            except Exception as exc:
                result.update(success=False, error=f'port close failure: {exc}')
            result['elapsed_s'] = self.clock()-start
            save(self.output/'result.json', result)
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    new = sub.add_parser('new-calibration'); new.add_argument('--output',required=True)
    newplan = sub.add_parser('new-plan')
    newplan.add_argument('--purpose',choices=('current_calibration_capture','impedance_characterization','verification_trials'),required=True)
    newplan.add_argument('--test',choices=('12','13','16A','17','18'));newplan.add_argument('--output',required=True)
    obs = sub.add_parser('observe')
    for field in ('input','evidence'): obs.add_argument('--'+field,required=True)
    obs.add_argument('--code',type=int,required=True)
    obs.add_argument('--voltage-v',type=float,required=True)
    obs.add_argument('--voltage-uncertainty-v',type=float,required=True)
    comp = sub.add_parser('compile-calibration'); comp.add_argument('--input',default=''); comp.add_argument('--output',required=True)
    check = sub.add_parser('check-plan'); check.add_argument('--plan',required=True); check.add_argument('--calibration')
    cap = sub.add_parser('capture'); cap.add_argument('--plan',required=True); cap.add_argument('--calibration')
    cap.add_argument('--port',required=True); cap.add_argument('--output',required=True)
    attach=sub.add_parser('attach-instruments');attach.add_argument('--session',required=True)
    attach.add_argument('--calibration');attach.add_argument('files',nargs='+')
    args = parser.parse_args()
    if args.command == 'new-calibration': save(args.output,template())
    elif args.command == 'new-plan':
        test=int(args.test) if args.test and args.test.isdigit() else args.test
        save(args.output,plan_template(args.purpose,test))
    elif args.command == 'observe': observe(args.input,args.code,args.voltage_v,args.voltage_uncertainty_v,args.evidence)
    elif args.command == 'compile-calibration': compile_calibration(args.input,args.output)
    elif args.command == 'attach-instruments':
        attach_instruments(args.session,args.files,load_calibration(args.calibration) if args.calibration else None)
    else:
        cal = load_calibration(args.calibration) if args.calibration else None
        plan = json.loads(Path(args.plan).read_text(encoding='utf8'))
        validate_plan(plan,cal)
        if args.command == 'capture':
            # Explicit CLI only. No DTR/RTS reset and no automatic reconnection.
            import serial
            link=serial.Serial(port=None,baudrate=115200,timeout=.1,write_timeout=2)
            link.dtr=False; link.rts=False; link.port=args.port
            try:
                link.open()
                result=Capture(link,args.output).run(plan,cal)
            finally:
                link.close()
            print(json.dumps(result,indent=2)); return 0 if result['success'] else 1
    return 0


if __name__ == '__main__':
    try: sys.exit(main())
    except (ValueError,OSError,KeyError) as exc:
        print(f'FAILED: {exc}',file=sys.stderr); sys.exit(2)
