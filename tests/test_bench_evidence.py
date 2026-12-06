"""Synthetic transport/measurement fixtures only; never accesses a serial port."""
import copy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('bench_evidence',ROOT/'tools/bench_evidence.py')
b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)


def plan():
    return dict(schema=1,purpose='current_calibration_capture',test=None,elf='a'*64,
                board_id='123456789abc',mode='STIM_BENCH',calibration_sha256='UNAVAILABLE',
                fixture_id='SYNTHETIC',load_id='SYNTHETIC',actual_load_ohm=1000,nominal_load_ohm=1000,
                actual_load_uncertainty_ohm=1,load_meter_id='UNIT_TEST',load_meter_accuracy_record='SYNTHETIC',
                waveform_instrument_id='UNIT_TEST',waveform_accuracy_record='SYNTHETIC',waveform_setup_record='SYNTHETIC',
                width_us=250,cycles=2,first_run_id=100,kind='code',value=10,
                action='pulse',period_s=2,fixture_confirmed_no_person=True)


class Link:
    def __init__(self, wrong=False, fail=False, disconnect=False):
        self.buffer=bytearray();self.tx=bytearray();self.commands=[];self.closed=False
        self.wrong,self.fail,self.disconnect=wrong,fail,disconnect
    def write(self,data):
        part=bytes(data[:3]);self.tx.extend(part) # deliberately partial writes
        if b'\n' in self.tx:
            cmd=bytes(self.tx).decode().strip();self.commands.append(cmd);self.tx.clear()
            if cmd.startswith('bench_identity '):
                row={k:plan()[k] for k in ('elf','board_id','mode','calibration_sha256')}
                row.update(schema=1,challenge=int(cmd.split()[1]),code_cap=b.CODE_CAP,fault=False,output_enabled=False,emg_running=False)
                if self.wrong:row['elf']='b'*64
                line='BENCH_ID '+json.dumps(row)
            else:
                row=dict(schema=1,run=int(cmd.split()[1]),ok=not self.fail,cleanup=not self.fail,
                         fired=1,width_us=250,code=10,fired_known=True,raw_imp=False)
                line='BENCH_RESULT '+json.dumps(row)
            self.buffer.extend((line+'\r\r\n').encode())
        return len(part)
    def flush(self):pass
    def read(self,n):
        if self.disconnect and len(self.commands)>1:raise OSError('disconnected')
        part=bytes(self.buffer[:7]);del self.buffer[:7];return part
    def close(self):self.closed=True


class EvidenceTests(unittest.TestCase):
    def calibration(self,folder):
        folder=Path(folder);e=folder/'scope.bin';e.write_bytes(b'SYNTHETIC UNIT FIXTURE')
        d=b.template();d.update(board_id='123456789abc',fixture_id='SYNTHETIC',load_id='R1',
            load_ohm=1000,resistance_uncertainty_ohm=1,meter_id='DMM',meter_accuracy_record='unit fixture',
            voltage_instrument_id='SCOPE',voltage_accuracy_record='unit fixture',reviewer='UNIT_TEST',
            approved_for_current_setting=True,observations=[dict(code=c,pulse_voltage_v=v,
                voltage_uncertainty_v=.001,evidence_file=e.name,evidence_sha256=b.digest(e))
                for c,v in [(0,0),(21,4)]])
        p=folder/'cal.json';b.save(p,d);return p,d

    def test_empty_header_has_no_nominal_table(self):
        with tempfile.TemporaryDirectory() as f:
            p=Path(f)/'cal.hpp';b.compile_calibration('',p)
            self.assertIn('UNAVAILABLE',p.read_text());self.assertIn('width_us = 0',p.read_text())

    def test_valid_measured_import_and_no_extrapolation(self):
        with tempfile.TemporaryDirectory() as f:
            p,d=self.calibration(f);data,points,sha=b.load_calibration(p)
            self.assertEqual(21,b.resolve_current(points,4))
            for ma in (-1,4.01,30,float('nan'),float('inf')):
                with self.assertRaises(ValueError):b.resolve_current(points,ma)
            b.compile_calibration(str(p),Path(f)/'header.hpp')

    def test_invalid_tables_and_missing_metadata_reject(self):
        changes=[('approved_for_current_setting',False),('load_ohm',None),('load_ohm',float('nan')),
                 ('resistance_uncertainty_ohm',0),('board_id',''),('reviewer',''),('meter_accuracy_record','')]
        for key,value in changes:
            with self.subTest(key=key,value=value),tempfile.TemporaryDirectory() as f:
                p,d=self.calibration(f);d[key]=value;p.write_text(json.dumps(d))
                with self.assertRaises(ValueError):b.load_calibration(p)
        for key,value in [('code',b.CODE_CAP+1),('pulse_voltage_v',float('inf')),('pulse_voltage_v',-1),
                          ('voltage_uncertainty_v',None),('evidence_sha256','0'*64)]:
            with self.subTest(key=key),tempfile.TemporaryDirectory() as f:
                p,d=self.calibration(f);d['observations'][1][key]=value;p.write_text(json.dumps(d))
                with self.assertRaises(ValueError):b.load_calibration(p)

    def test_observe_preserves_history_and_invalidates_approval(self):
        with tempfile.TemporaryDirectory() as f:
            p,d=self.calibration(f);old=b.digest(p)
            b.observe(p,20,3,.01,Path(f)/'scope.bin')
            self.assertTrue(p.with_name(p.name+'.'+old+'.history').exists())
            self.assertFalse(json.loads(p.read_text())['approved_for_current_setting'])

    def test_verification_cannot_use_raw_code_or_absent_calibration(self):
        p=plan();p.update(purpose='verification_trials',test=12,cycles=30)
        with self.assertRaises(ValueError):b.validate_plan(p)
        p.update(kind='ma',value=10)
        with self.assertRaisesRegex(ValueError,'measured calibration'):b.validate_plan(p)
        with tempfile.TemporaryDirectory() as f:
            file,_=self.calibration(f);cal=b.load_calibration(file)
            p.update(calibration_sha256=cal[2],load_id='R1')
            with self.assertRaisesRegex(ValueError,'outside measured range'):b.validate_plan(p,cal)

    def test_invalid_plan_never_touches_transport(self):
        for field,value in [('value',b.CODE_CAP+1),('cycles',31),('fixture_confirmed_no_person',False),
                            ('mode','REAL_NO_STIM'),('width_us',301),('period_s',0),
                            ('actual_load_uncertainty_ohm',None),('waveform_accuracy_record','')]:
            link=Link();p=plan();p[field]=value
            with tempfile.TemporaryDirectory() as f,self.assertRaises(ValueError):
                b.Capture(link,Path(f)/'run').run(p)
            self.assertEqual([],link.commands)

    def test_success_partial_write_complete_evidence_and_close(self):
        link=Link()
        with tempfile.TemporaryDirectory() as f:
            result=b.Capture(link,Path(f)/'run',sleep=lambda n:None).run(plan())
            self.assertTrue(result['success']);self.assertTrue(result['host_saved'])
            self.assertTrue(result['device_complete']);self.assertEqual(3,len(link.commands))
            self.assertEqual(2,len(result['trials']));self.assertTrue(link.closed)
            self.assertEqual(b.digest(Path(f)/'run/uart.raw'),result['evidence_sha256']['uart.raw'])

    def test_wrong_identity_prevents_pulse(self):
        link=Link(wrong=True)
        with tempfile.TemporaryDirectory() as f:
            result=b.Capture(link,Path(f)/'run').run(plan())
            self.assertFalse(result['success']);self.assertEqual(['bench_identity 100'],link.commands)
            self.assertTrue(link.closed)

    def test_failure_or_disconnect_stops_without_retry(self):
        for kwargs in [dict(fail=True),dict(disconnect=True)]:
            link=Link(**kwargs)
            with tempfile.TemporaryDirectory() as f:
                result=b.Capture(link,Path(f)/'run').run(plan())
                self.assertFalse(result['success']);self.assertFalse(result['host_saved'])
                self.assertFalse(result['device_complete']);self.assertEqual(2,len(link.commands))
                self.assertTrue(link.closed);self.assertTrue((Path(f)/'run/result.json').exists())

    def test_disk_failure_blocks_next_pulse(self):
        link=Link();real_save=b.save
        def failed(path,obj):
            if Path(path).name=='trial-01.json':raise OSError('disk full')
            return real_save(path,obj)
        with tempfile.TemporaryDirectory() as f,patch.object(b,'save',side_effect=failed):
            result=b.Capture(link,Path(f)/'run').run(plan())
            self.assertFalse(result['success']);self.assertEqual(2,len(link.commands));self.assertTrue(link.closed)

    def test_templates_are_unconfigured_and_cannot_execute(self):
        for test in (12,13,'16A',17,18):
            p=b.plan_template('verification_trials',test)
            with self.assertRaises(ValueError):b.validate_plan(p)
        with self.assertRaises(ValueError):b.plan_template('impedance_characterization',15)

    def test_calibration_cannot_be_relabelled_as_verification_data(self):
        with tempfile.TemporaryDirectory() as f:
            p,d=self.calibration(f);cal=b.load_calibration(p)
            session=Path(f)/'session';session.mkdir()
            config=plan();config.update(purpose='verification_trials',calibration_sha256=cal[2])
            b.save(session/'plan.json',config)
            with self.assertRaisesRegex(ValueError,'cannot reuse calibration'):
                b.attach_instruments(session,[Path(f)/'scope.bin'],cal)

    def test_current_scope_cannot_change_board_fixture_load_or_width(self):
        with tempfile.TemporaryDirectory() as f:
            file,_=self.calibration(f);cal=b.load_calibration(file)
            p=plan();p.update(purpose='verification_trials',test=18,kind='ma',action='train',
                             value=4,load_id='R1',calibration_sha256=cal[2])
            b.validate_plan(p,cal)
            for field,value in [('actual_load_ohm',500),('width_us',200),('board_id','a'*12),
                                ('fixture_id','DIFFERENT'),('load_id','DIFFERENT')]:
                bad=copy.deepcopy(p);bad[field]=value
                with self.subTest(field=field),self.assertRaises(ValueError):b.validate_plan(bad,cal)

    def test_written_measurement_evidence_cannot_change_after_import(self):
        with tempfile.TemporaryDirectory() as f:
            file,_=self.calibration(f)
            (Path(f)/'scope.bin').write_bytes(b'CHANGED')
            with self.assertRaisesRegex(ValueError,'missing/changed'):b.load_calibration(file)

    def test_test13_varies_load_without_retuning_current_mapping(self):
        with tempfile.TemporaryDirectory() as f:
            file,data=self.calibration(f)
            # Synthetic boundary fixture ONLY: tests policy with a 30 mA point
            # below the code cap; no such measured calibration is delivered.
            data['observations'][1]['pulse_voltage_v']=30
            file.write_text(json.dumps(data));cal=b.load_calibration(file)
            p=plan();p.update(purpose='verification_trials',test=13,kind='ma',value=30,
                             calibration_sha256=cal[2],load_id='INDEPENDENT_TEST_LOAD')
            for nominal,actual in [(500,499.7),(1000,1001.3),(2000,1998.2)]:
                p.update(nominal_load_ohm=nominal,actual_load_ohm=actual)
                b.validate_plan(p,cal)
                self.assertEqual(21,b.resolve_current(cal[1],p['value']))
            p['nominal_load_ohm']=5000
            with self.assertRaises(ValueError):b.validate_plan(p,cal)

    def test_instruments_are_hash_sealed_without_claiming_a_pass(self):
        with tempfile.TemporaryDirectory() as f:
            session=Path(f)/'session';session.mkdir();b.save(session/'plan.json',plan())
            source=Path(f)/'actual-scope.csv';source.write_bytes(b'SYNTHETIC TEST ONLY')
            b.attach_instruments(session,[source])
            record=json.loads((session/'instruments/manifest.json').read_text())
            self.assertIsNone(record['formal_verification_pass'])
            self.assertEqual(b.digest(source),record['files'][0]['sha256'])

    def test_cancellation_retains_evidence_closes_and_never_retries(self):
        link=Link();real_read=link.read
        def cancelled(n):
            if len(link.commands)>1:raise KeyboardInterrupt()
            return real_read(n)
        link.read=cancelled
        with tempfile.TemporaryDirectory() as f:
            result=b.Capture(link,Path(f)/'run').run(plan())
            self.assertFalse(result['success']);self.assertIn('cancelled',result['error'])
            self.assertEqual(2,len(link.commands));self.assertTrue(link.closed)
            self.assertTrue((Path(f)/'run/uart.raw').exists())


if __name__=='__main__':unittest.main()
