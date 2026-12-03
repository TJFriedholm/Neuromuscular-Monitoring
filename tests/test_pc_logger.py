"""Protocol/disk failure tests use an in-memory device, never a serial port."""
import csv
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest
from unittest import mock
from types import SimpleNamespace
import zlib
from collections import deque
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import pc_logger as m

ELF='a'*64
CONFIG={'run_id':'unit_fixture_run','mode':'REAL_NO_STIM','test':14,'expected_elf_sha256':ELF,
        'reference_mv_pp':1.0,'uncertainty_mv_pp':0.01,'equipment_ids':'UNIT_TEST_FIXTURE_NOT_CALIBRATION',
        'input_frequency_hz':100,'setup_confirmed':True}


def capture(state=2):
    rows=['NMT_TEST14_BEGIN','meta,schema,1','meta,firmware,nmt_verification; ESP-IDF v5.5.5; ELF '+ELF,
          'meta,plan_sha256,'+m.PLAN_SHA,'meta,gain,47.5','meta,setup_ids,'+CONFIG['equipment_ids'],
          'meta,reference_mv_pp,1','meta,uncertainty_mv_pp,0.01','meta,state,'+str(state),
          'meta,cleanup_ok,1','meta,formal_verification,NOT_ASSESSED']
    if state==3:rows+=['meta,raw_sample_count,1','sample,0,0,nan']
    else:
        count=5 if state==2 else 1  # 5 windows: docs/VERIFICATION_SAMPLE_SIZE.md
        rows+=['meta,raw_sample_count,'+str(2*count),'meta,windows,5']
        for i in range(count):rows += [f'sample,{2*i},{i*1000000},-0.5',f'sample,{2*i+1},{i*1000000+1},0.5']
        for i in range(count):rows += [f'window,{i+1},{i*1000000},{(i+1)*1000000},2,2,1,0']
    return ('\n'.join(rows+['NMT_TEST14_END'])+'\n').encode()


class Device:
    def __init__(self,fault='',state=2):
        self.frames=deque();self.sent=[];self.counter=0;self.closed=False;self.nonce=None;self.fault=fault;self.csv=capture(state);self.lock=threading.RLock();self.client_sequence=0;self.state=state;self.started=False
    def emit(self,kind,payload=b''):
        frame=m.encode(kind,self.nonce,self.counter,payload);self.counter+=1
        if kind=='DATA' and self.fault=='corrupt':frame=frame[:-4]+b'000\n';self.fault='corrupted'
        if kind=='DATA' and self.fault=='drop':self.fault='dropped';return
        self.frames.append(frame)
    def write(self,data):
        # Like a real port: bytes may arrive in pieces (paced sends) and an empty
        # line (sent before HELLO) is not a frame. Process complete lines only.
        with self.lock:
            self.rx=getattr(self,'rx',b'')+bytes(data)
            while b'\n' in self.rx:
                line,_,self.rx=self.rx.partition(b'\n')
                if line.strip():self.frame(line+b'\n')
            return len(data)
    def frame(self,data):
        with self.lock:
            kind,nonce,seq,payload=m.decode(data);self.sent.append(kind)
            if seq!=self.client_sequence:raise AssertionError('Host sequence raced')
            self.client_sequence=seq+1;self.nonce=nonce
            if kind=='HELLO':
                self.hello_payload=payload
                if self.fault!='legacy':self.emit('WELCOME',('DEMO' if self.fault=='mode' else 'REAL_NO_STIM')+'|'+('f'*64 if self.fault=='elf' else ELF))
            elif kind=='CHECK':
                if self.fault!='no_check':
                    self.emit('CHECKACK',(b'0'*32 if self.fault=='challenge' else payload)+(b'|READY' if self.fault=='armed' else b'|NOT_CONFIGURED'))
                    if self.fault=='check_crc':self.frames[-1]=self.frames[-1][:-4]+b'xxx\n'
                    if self.fault=='check_gap':self.counter+=1
            elif kind=='CHECKEND':
                if self.fault!='no_close':self.emit('CHECKCLOSED','NOT_CONFIGURED')
            elif kind=='CONFIG':self.proof=f'{zlib.crc32(payload):08x}';self.emit('CONFIGURED','00000000' if self.fault=='proof' else self.proof)
            elif kind=='READY':
                if self.fault!='no_ready_ack':self.emit('READYACK','disk_preflight_confirmed')
            elif kind=='PING':self.emit('STATUS',f'{self.state if self.started else 0}|0|0|1|0|0|0')
            elif kind in ('RUN','EXPORT'):
                self.started=True
                self.emit('RUNNING','14');self.emit('CSVBEGIN',CONFIG['run_id'])
                for i in range(0,len(self.csv),192):self.emit('DATA',self.csv[i:i+192])
                if self.fault!='no_end':self.emit('DONE',f'{len(self.csv)}:{zlib.crc32(self.csv):08x}')
            elif kind=='SAVED' and self.fault!='no_save_ack':self.emit('SAVEDACK',payload)
            return len(data)
    def read(self,n):
        with self.lock:
            if (self.fault=='disconnect' and 'RUN' in self.sent) or (self.fault=='check_disconnect' and 'CHECK' in self.sent):raise OSError('injected unplug')
            if self.frames:
                # Fragment every protocol line deliberately.
                data=self.frames.popleft();first,rest=data[:71],data[71:]
                if rest:self.frames.appendleft(rest)
                return first
        time.sleep(.001);return b''
    def close(self):self.closed=True
    def flush(self):pass


class LoggerTests(unittest.TestCase):
    def execute(self,folder,device=None,**kw):
        d=device or Device();logger=m.Logger(d,CONFIG,Path(folder)/'run',session='b'*32,timeout=.5,heartbeat_interval=.015,**kw)
        return logger,d
    def test_success_requires_handshake_and_durable_saved_ack(self):
        with tempfile.TemporaryDirectory() as t:
            log,d=self.execute(t);result=log.execute(start=True)
            self.assertTrue(result['host_saved']);self.assertTrue(result['device_completed']);self.assertTrue(result['device_save_acknowledged']);self.assertTrue(d.closed)
            self.assertEqual(['HELLO','CONFIG','READY'],d.sent[:3]);self.assertIn('SAVED',d.sent)
            self.assertTrue((Path(t)/'run/samples.csv').exists());self.assertEqual('NOT_ASSESSED',result['formal_verification'])
            marker=json.loads((Path(t)/'run/HOST_SAVED.json').read_text());self.assertEqual(CONFIG['run_id'],marker['run_id'])
            for name,expected in marker['files_sha256'].items():self.assertEqual(expected,__import__('hashlib').sha256((Path(t)/'run'/name).read_bytes()).hexdigest())
    def test_failed_and_cancelled_data_are_saved_without_completion_claim(self):
        for state in [3,4]:
            with self.subTest(state=state),tempfile.TemporaryDirectory() as t:
                log,d=self.execute(t,Device(state=state));result=log.execute(start=True)
                self.assertTrue(result['host_saved']);self.assertFalse(result['device_completed']);self.assertEqual('NOT_ASSESSED',result['formal_verification'])
                if state==3:self.assertIn('nan',(Path(t)/'run/samples.csv').read_text())
    def test_demo_or_wrong_configuration_proof_never_arms(self):
        for fault in ['mode','proof','no_ready_ack']:
            with self.subTest(fault=fault),tempfile.TemporaryDirectory() as t:
                log,d=self.execute(t,Device(fault))
                with self.assertRaises((ValueError,TimeoutError)):log.execute(start=True)
                self.assertNotIn('RUN',d.sent);self.assertNotIn('SAVED',d.sent);self.assertTrue(d.closed)
    def test_missing_or_corrupt_frames_stop_and_keep_raw(self):
        for fault in ['drop','corrupt','no_end','disconnect']:
            with self.subTest(fault=fault),tempfile.TemporaryDirectory() as t:
                log,d=self.execute(t,Device(fault))
                with self.assertRaises((ValueError,TimeoutError,OSError)):log.execute(start=True)
                self.assertNotIn('SAVED',d.sent);self.assertIn('STOP',d.sent);self.assertTrue((Path(t)/'run/test14-export.csv.partial').exists());self.assertTrue(d.closed)
                self.assertFalse((Path(t)/'run/HOST_SAVED.json').exists())
    def test_intact_transport_cannot_hide_invalid_raw_data_or_wrong_metadata(self):
        for old,new in [(b'sample,1,1,0.5',b'sample,9,1,0.5'),(CONFIG['equipment_ids'].encode(),b'WRONG_SETUP')]:
            with self.subTest(old=old),tempfile.TemporaryDirectory() as t:
                d=Device();d.csv=d.csv.replace(old,new);log,d=self.execute(t,d)
                with self.assertRaises(ValueError):log.execute(start=True)
                self.assertNotIn('SAVED',d.sent);self.assertFalse((Path(t)/'run/HOST_SAVED.json').exists())
    def test_host_saved_and_device_ack_are_separate(self):
        with tempfile.TemporaryDirectory() as t:
            log,d=self.execute(t,Device('no_save_ack'))
            with self.assertRaises(TimeoutError):log.execute(start=True)
            result=json.loads((Path(t)/'run/result.json').read_text());self.assertTrue(result['host_saved']);self.assertFalse(result['device_save_acknowledged'])
    def test_disk_preflight_failure_sends_nothing(self):
        with tempfile.TemporaryDirectory() as t:
            d=Device()
            def fail(fd):raise OSError('injected disk full')
            with self.assertRaises(OSError):self.execute(t,d,sync=fail)
            self.assertEqual([],d.sent)
    def test_disk_failure_after_device_completion_never_sends_saved(self):
        with tempfile.TemporaryDirectory() as t:
            calls=[0]
            def sync(fd):
                calls[0]+=1
                if calls[0]>=6:raise OSError('injected flush failure')
                os.fsync(fd)
            log,d=self.execute(t,sync=sync)
            with self.assertRaises(OSError):log.execute(start=True)
            self.assertNotIn('SAVED',d.sent);self.assertFalse(log.storage.result['host_saved']);self.assertTrue((Path(t)/'run/protocol-capture.bin').exists())
            self.assertTrue(log.storage.result['device_completed'])
    def test_configuration_requires_actual_metadata_and_expected_identity(self):
        for key,value in [('reference_mv_pp',None),('reference_mv_pp',0),('uncertainty_mv_pp',float('nan')),('equipment_ids','  '),('setup_confirmed',False),('expected_elf_sha256',''),('test',12),('mode','DEMO')]:
            with self.subTest(key=key):
                c=dict(CONFIG);c[key]=value
                with self.assertRaises(ValueError):m.configuration(c)
    def test_existing_output_is_never_replaced(self):
        with tempfile.TemporaryDirectory() as t:
            Path(t,'run').mkdir()
            with self.assertRaises(FileExistsError):self.execute(t)
    def test_crc_vector_and_binary_roundtrip(self):
        self.assertEqual(0xcbf43926,zlib.crc32(b'123456789'));data=m.encode('DATA','a'*32,42,b'x\0\n');self.assertEqual(('DATA','a'*32,42,b'x\0\n'),m.decode(data))
    def test_recovery_exports_without_starting_new_acquisition(self):
        with tempfile.TemporaryDirectory() as t:
            log,d=self.execute(t,Device(state=4));result=log.execute(recover=True)
            self.assertIn('EXPORT',d.sent);self.assertNotIn('RUN',d.sent);self.assertTrue(result['host_saved'])
    def test_heartbeat_stall_not_claimed_as_ready(self):
        sent=[];h=m.Heartbeat(lambda *x:sent.append(x),interval=.005,stall=.001);h.start();h.event.wait(1);h.close()
        self.assertIsInstance(h.error,TimeoutError);self.assertTrue(any(x[0]=='FAIL' for x in sent))

    def test_link_check_identity_only_never_configures_arms_or_exports(self):
        for mode,fault in [('REAL_NO_STIM',''),('DEMO','mode')]:
            with self.subTest(mode=mode),tempfile.TemporaryDirectory() as t:
                d=Device(fault);log=m.LinkChecker(d,mode,ELF,Path(t)/'check',interval=0)
                result=log.execute()
                self.assertTrue(result['check_success']);self.assertTrue(result['connection_verified']);self.assertTrue(d.closed)
                self.assertEqual(['HELLO','CHECK','CHECK','CHECK','CHECKEND'],d.sent);self.assertEqual(b'CHECK1',d.hello_payload)
                self.assertFalse(result['pc_logger_ready']);self.assertFalse(result['test_configured']);self.assertFalse(result['recording_armed'])
                self.assertEqual({'mode':mode,'expected_elf_sha256':ELF},json.loads((Path(t)/'check/configuration.json').read_text()))
                self.assertEqual(3,len(result['probes']));self.assertFalse(list((Path(t)/'check').glob('*.csv*')))
                saved=json.loads((Path(t)/'check/result.json').read_text());self.assertTrue(saved['check_success'])
                self.assertEqual('NOT_ASSESSED',saved['formal_verification'])

    def test_link_check_transport_identity_close_and_disk_failures_never_arm(self):
        for fault in ['mode','elf','legacy','challenge','armed','no_check','check_crc','check_gap','check_disconnect','no_close','disk']:
            with self.subTest(fault=fault),tempfile.TemporaryDirectory() as t:
                d=Device(fault);calls=[0]
                def sync(fd):
                    calls[0]+=1
                    if fault=='disk' and calls[0]>=4:raise OSError('injected check evidence disk failure')
                    os.fsync(fd)
                log=m.LinkChecker(d,'REAL_NO_STIM',ELF,Path(t)/'check',timeout=.025,interval=0,sync=sync)
                with self.assertRaises((ValueError,TimeoutError,OSError)):log.execute()
                self.assertTrue(d.closed);self.assertFalse(log.storage.result['check_success'])
                self.assertFalse(log.storage.result['recording_armed']);self.assertFalse(log.storage.result['pc_logger_ready'])
                self.assertTrue(set(d.sent)<={'HELLO','CHECK','CHECKEND'});self.assertFalse(d.started)
                self.assertTrue((Path(t)/'check/protocol-capture.bin').exists())

    def test_link_check_api_rejects_recording_verbs_and_actions(self):
        for action in ['start','recover']:
            with self.subTest(action=action),tempfile.TemporaryDirectory() as t:
                d=Device();log=m.LinkChecker(d,'REAL_NO_STIM',ELF,Path(t)/'check',interval=0)
                for verb in ['CONFIG','READY','RUN','EXPORT','SAVED','PING','STOP','FAIL']:
                    with self.assertRaises(ValueError):log.send(verb,'anything')
                with self.assertRaises(ValueError):log.execute(**{action:True})
                self.assertEqual([],d.sent);self.assertTrue(d.closed)

    def test_check_cli_gates_before_serial_import_or_open(self):
        args=['pc_logger.py','--port','UNUSED_FAKE_PORT','--output','unused','--check-link']
        for extra in [[],['--expected-mode','REAL_NO_STIM','--expected-elf','short'],['--start'],['--recover'],['--config','unused.json']]:
            with self.subTest(extra=extra),mock.patch.object(sys,'argv',args+extra),mock.patch.dict(sys.modules,{'serial':None}):
                with self.assertRaises((SystemExit,ValueError)):m.main()

    def test_check_cli_success_and_open_failure_release_fake_port(self):
        for failed_open in [False,True]:
            with self.subTest(failed_open=failed_open),tempfile.TemporaryDirectory() as t:
                d=Device()
                def opening():
                    if failed_open:raise OSError('injected port unavailable')
                d.open=opening
                args=['pc_logger.py','--port','UNUSED_FAKE_PORT','--output',str(Path(t)/'check'),
                      '--check-link','--expected-mode','REAL_NO_STIM','--expected-elf',ELF]
                with mock.patch.object(sys,'argv',args),mock.patch.dict(sys.modules,{'serial':SimpleNamespace(Serial=lambda **kw:d)}),mock.patch.object(m.time,'sleep',lambda _:None):
                    if failed_open:
                        with self.assertRaises(OSError):m.main()
                    else:self.assertEqual(0,m.main())
                self.assertTrue(d.closed)
                saved=json.loads((Path(t)/'check/result.json').read_text());self.assertEqual(not failed_open,saved['check_success'])

    def test_check_close_or_final_evidence_failure_returns_failure(self):
        for fault in ['close','sync','file_close']:
            with self.subTest(fault=fault),tempfile.TemporaryDirectory() as t:
                d=Device();calls=[0]
                def sync(fd):
                    calls[0]+=1
                    # Three probe journals follow three preflight sync calls.
                    if fault=='sync' and calls[0]>=7:raise OSError('injected final evidence sync failure')
                    os.fsync(fd)
                if fault=='close':
                    def close():raise OSError('injected serial close failure')
                    d.close=close
                log=m.LinkChecker(d,'REAL_NO_STIM',ELF,Path(t)/'check',interval=0,sync=sync)
                if fault=='file_close':
                    raw=log.storage.raw
                    def file_close():raw.close();raise OSError('injected evidence file close failure')
                    log.storage.raw=SimpleNamespace(flush=raw.flush,fileno=raw.fileno,write=raw.write,close=file_close)
                result=log.execute();self.assertFalse(result['check_success'])
                self.assertFalse(result['recording_armed']);self.assertTrue(set(d.sent)<={'HELLO','CHECK','CHECKEND'})
                saved=json.loads((Path(t)/'check/result.json').read_text());self.assertFalse(saved['check_success'])

    def test_check_response_timer_starts_after_open_and_flushed_hello(self):
        with tempfile.TemporaryDirectory() as t:
            clock=[0.0];flushes=[];anchors=[];d=Device();read=d.read
            def flush():
                flushes.append(d.sent[-1])
                if d.sent[-1]=='HELLO':clock[0]+=4  # delayed host TX drain
            d.flush=flush
            with mock.patch.object(m.time,'monotonic',lambda:clock[0]):
                log=m.LinkChecker(d,'REAL_NO_STIM',ELF,Path(t)/'check',timeout=.5,interval=0)
                def reading(n):
                    anchors.append(log.last_rx);clock[0]+=.01;return read(n)
                d.read=reading;clock[0]=5  # port-open delay after logger construction
                result=log.execute()
                self.assertTrue(result['check_success']);self.assertTrue(d.closed)
                self.assertEqual(['HELLO','CHECK','CHECK','CHECK','CHECKEND'],flushes)
                self.assertEqual(9.0,anchors[0])

    def test_check_partial_write_or_flush_failure_never_arms(self):
        for fault in ['short','flush']:
            with self.subTest(fault=fault),tempfile.TemporaryDirectory() as t:
                d=Device()
                if fault=='short':d.write=lambda raw:len(raw)-1
                else:
                    def flush():raise OSError('injected TX drain failure')
                    d.flush=flush
                log=m.LinkChecker(d,'REAL_NO_STIM',ELF,Path(t)/'check',timeout=.05,interval=0)
                with self.assertRaises(OSError):log.execute()
                self.assertTrue(d.closed);self.assertFalse(log.storage.result['check_success'])
                self.assertFalse(log.storage.result['recording_armed']);self.assertNotIn('CONFIG',d.sent)

    def test_transmit_heartbeat_cannot_mask_missing_device_response(self):
        with tempfile.TemporaryDirectory() as t:
            clock=[0.0];d=Device()
            with mock.patch.object(m.time,'monotonic',lambda:clock[0]):
                log=m.Logger(d,CONFIG,Path(t)/'run',timeout=.1)
                try:
                    clock[0]=2;log.send('PING');d.frames.clear()  # drop the device reply
                    with self.assertRaises(TimeoutError):log.poll()
                finally:log.storage.close();d.close()

if __name__=='__main__':unittest.main(verbosity=2)
