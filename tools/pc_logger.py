"""PC-supervised NO-STIM Test 14 logger. No reset, flash or stimulation APIs.

Serial is imported/opened only by main(), after explicit port/config/output.
Tests inject a transport; all recording timestamps/data originate on the device.
"""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import secrets
import threading
import time
import zlib
from collections import deque

try:
    from .extract_test14 import extract
except ImportError:
    from extract_test14 import extract

PLAN_SHA='1832b7dd9e71b3b9bda519cdb1ed60547a6fee1dc6069923d04ccfebff1b0d1d'
MAX_CSV=16*1024*1024


def link_identity(mode,elf):
    if mode not in ('REAL_NO_STIM','DEMO'):raise ValueError('Explicit expected firmware mode required')
    if not isinstance(elf,str) or not re.fullmatch(r'[a-f0-9]{64}',elf):raise ValueError('Exact expected firmware ELF SHA-256 required')
    return {'mode':mode,'expected_elf_sha256':elf}


def encode(kind,session,sequence,payload=b''):
    if isinstance(payload,str):payload=payload.encode('ascii')
    if not re.fullmatch(r'[A-Z_]+',kind) or not re.fullmatch(r'[a-f0-9]{32}',session) or not 0<=sequence<=0xffffffff or len(payload)>480:
        raise ValueError('Invalid frame fields')
    body=f'NMT1|{kind}|{session}|{sequence}|{payload.hex()}'.encode('ascii')
    return b'@'+body+b'|'+f'{zlib.crc32(body):08x}'.encode()+b'\n'


def decode(raw):
    line=raw.rstrip(b'\r\n')
    if len(line)>1100:raise ValueError('Overlong frame')
    fields=line.split(b'|')
    if len(fields)!=6 or fields[0]!=b'@NMT1':raise ValueError('Invalid protocol frame')
    body=b'|'.join(fields[:-1])[1:]
    if not re.fullmatch(b'[a-f0-9]{8}',fields[5]) or zlib.crc32(body)!=int(fields[5],16):raise ValueError('Frame CRC mismatch')
    kind=fields[1].decode('ascii');session=fields[2].decode('ascii')
    if not re.fullmatch(r'[A-Z_]+',kind) or not re.fullmatch(r'[a-f0-9]{32}',session) or not re.fullmatch(b'[0-9]{1,10}',fields[3]):raise ValueError('Invalid frame header')
    sequence=int(fields[3]);data=fields[4]
    if sequence>0xffffffff or len(data)%2 or len(data)>960 or not re.fullmatch(b'[a-f0-9]*',data):raise ValueError('Invalid frame payload')
    return kind,session,sequence,bytes.fromhex(data.decode('ascii'))


def configuration(config):
    c=dict(config)
    if c.get('test')!=14 or c.get('mode')!='REAL_NO_STIM':raise ValueError('Only implemented real NO-STIM Test 14 can be armed')
    if not isinstance(c.get('run_id'),str) or not re.fullmatch(r'[A-Za-z0-9_-]{1,48}',c['run_id']):raise ValueError('Unique run_id required')
    if not isinstance(c.get('expected_elf_sha256'),str) or not re.fullmatch(r'[a-f0-9]{64}',c['expected_elf_sha256']):raise ValueError('Exact expected new firmware ELF SHA-256 required')
    for key in ('reference_mv_pp','uncertainty_mv_pp'):
        value=c.get(key)
        if isinstance(value,bool) or not isinstance(value,(int,float)) or not math.isfinite(value):raise ValueError('Actual finite measured '+key+' required')
    if c['reference_mv_pp']<=0 or c['uncertainty_mv_pp']<0:raise ValueError('Invalid measured reference/uncertainty')
    ids=c.get('equipment_ids')
    if not isinstance(ids,str) or not 3<=len(ids)<=150 or not ids.strip() or not ids.isascii() or any(ord(ch)<32 or ord(ch)>126 for ch in ids):raise ValueError('Run/operator/PCB/source/fixture/meter calibration IDs required')
    if c.get('setup_confirmed') is not True or c.get('input_frequency_hz')!=100:raise ValueError('Actual reference, 100 Hz input, bias and settling confirmation required')
    payload=f"{c['run_id']}|{c['reference_mv_pp']:.17g}|{c['uncertainty_mv_pp']:.17g}|1|{ids}".encode('ascii')
    if len(payload)>480:raise ValueError('Configuration exceeds protocol bounds')
    return c,payload


def durable_json(path,value,sync=os.fsync):
    path=Path(path);temp=path.with_name(path.name+'.tmp')
    with temp.open('w',encoding='utf8') as f:
        json.dump(value,f,indent=2,allow_nan=False);f.write('\n');f.flush();sync(f.fileno())
    os.replace(temp,path)


class Storage:
    def __init__(self,output,config,session,sync=os.fsync,*,check_link=False):
        self.path=Path(output);self.path.mkdir(parents=True,exist_ok=False)
        self.sync=sync;self.raw=None;self.csv=None
        self.result={'session':session,'run_id':config.get('run_id'),'pc_logger_ready':False,'device_completed':False,
                     'device_transfer_complete':False,'host_saved':False,'device_save_acknowledged':False,
                     'formal_verification':'NOT_ASSESSED'}
        try:
            durable_json(self.path/'configuration.json',config,sync)
            self.raw=(self.path/'protocol-capture.bin').open('xb')
            if not check_link:self.csv=(self.path/'test14-export.csv.partial').open('xb')
            for f in (self.raw,self.csv):
                if f is not None:f.flush();sync(f.fileno())
            self.journal()
        except BaseException:
            self.close();raise
    def journal(self):durable_json(self.path/'result.json',self.result,self.sync)
    def capture(self,data):
        if self.raw is not None:
            if self.raw.write(data)!=len(data):raise OSError('Short raw capture write')
            self.raw.flush()
    def data(self,data):
        if self.csv.write(data)!=len(data):raise OSError('Short acquisition CSV write')
        self.csv.flush()
    def finish(self,config,count,crc):
        for f in (self.raw,self.csv):f.flush();self.sync(f.fileno());f.close()
        self.raw=self.csv=None
        file=self.path/'test14-export.csv.partial';data=file.read_bytes()
        if len(data)!=count or zlib.crc32(data)!=crc:raise ValueError('Saved-file transfer length/CRC mismatch')
        meta,samples,windows,preview=extract(data.decode('utf8'))
        if 'ELF '+config['expected_elf_sha256'] not in meta['firmware'] or 'ESP-IDF v5.5.5' not in meta['firmware']:raise ValueError('CSV firmware identity differs from handshake/config')
        if meta['plan_sha256']!=PLAN_SHA or meta.get('gain')!='47.5' or meta.get('setup_ids')!=config['equipment_ids']:raise ValueError('CSV plan/gain/equipment metadata mismatch')
        for key in ('reference_mv_pp','uncertainty_mv_pp'):
            if not math.isclose(float(meta[key]),config[key],rel_tol=1e-8,abs_tol=0):raise ValueError('CSV measured reference mismatch')
        if int(meta.get('raw_sample_count','-1'))!=len(samples):raise ValueError('CSV raw sample count mismatch')
        self.result['device_completed']=meta['state']=='2'
        self.result['device_state']={'2':'complete','3':'failed','4':'cancelled'}[meta['state']]
        for name,header,rows in [('samples.csv',['index','read_time_us','input_mv'],samples),('windows.csv',['number','start_us','end_us','samples','rate_sps','p2p_mv','signed_relative_error_pct_preview'],windows)]:
            temp=self.path/(name+'.partial')
            with temp.open('x',newline='',encoding='utf8') as f:
                writer=csv.writer(f);writer.writerow(header);writer.writerows(rows);f.flush();self.sync(f.fileno())
            os.replace(temp,self.path/name)
        meta.update({'host_configuration':config,'capture_export_sha256':hashlib.sha256(data).hexdigest(),'preview_rows':preview})
        durable_json(self.path/'metadata.json',meta,self.sync)
        os.replace(file,self.path/'test14-export.csv')
        hashes={name:hashlib.sha256((self.path/name).read_bytes()).hexdigest() for name in
                ('configuration.json','protocol-capture.bin','test14-export.csv','samples.csv','windows.csv','metadata.json')}
        durable_json(self.path/'HOST_SAVED.json',{'run_id':config['run_id'],'files_sha256':hashes,'formal_verification':'NOT_ASSESSED'},self.sync)
        self.result.update({'host_saved':True,'samples':len(samples),'windows':len(windows),'csv_sha256':hashlib.sha256(data).hexdigest()})
        self.journal()
    def close(self):
        for name in ('raw','csv'):
            f=getattr(self,name,None)
            if f is not None:
                try:f.flush();self.sync(f.fileno())
                except OSError as error:self.result['partial_file_sync_error']=str(error)
                try:f.close()
                except OSError as error:self.result['partial_file_sync_error']='File close failed: '+str(error)
                setattr(self,name,None)


class Heartbeat:
    def __init__(self,send,interval=1.0,stall=10.0):
        self.send=send;self.interval=interval;self.stall=stall;self.event=threading.Event();self.error=None;self.last=time.monotonic()
        self.thread=threading.Thread(target=self.loop,name='nmt-logger-heartbeat',daemon=True)
    def touch(self):self.last=time.monotonic()
    def loop(self):
        while not self.event.wait(self.interval):
            try:
                if time.monotonic()-self.last>self.stall:
                    self.send('FAIL','host_progress_stalled');self.send('STOP');raise TimeoutError('Host disk/processing progress stalled')
                self.send('PING')
            except BaseException as e:self.error=e;self.event.set()
    def start(self):self.thread.start()
    def close(self):self.event.set();self.thread.join(timeout=3)


class Logger:
    def __init__(self,transport,config,output,*,session=None,sync=os.fsync,timeout=10.0,heartbeat_interval=1.0):
        self.config,self.payload=configuration(config)
        self._initialize(transport,output,session,sync,timeout,heartbeat_interval)
    def _initialize(self,transport,output,session,sync,timeout,heartbeat_interval,*,check_link=False):
        self.session=session or secrets.token_hex(16)
        if not re.fullmatch(r'[a-f0-9]{32}',self.session):raise ValueError('Session nonce must be 128-bit lowercase hex')
        self.transport=transport;self.storage=Storage(output,self.config,self.session,sync,check_link=check_link);self.timeout=timeout
        self.tx_sequence=0;self.rx_sequence=0;self.buffer=bytearray();self.frames=deque();self.lock=threading.Lock();self.last_rx=time.monotonic()
        self.heartbeat=Heartbeat(self.send,heartbeat_interval);self.started_heartbeat=False
    def send(self,kind,payload=b''):
        with self.lock:
            frame=encode(kind,self.session,self.tx_sequence,payload)
            # The device reads its 128-byte UART FIFO by polling (no driver), so a
            # long frame sent at full speed overflows it (measured 2026-12-03 on
            # macOS: WELCOME received, CONFIG lost). main() sets pace to send
            # 32-byte pieces with a pause between them; tests leave it at 0.
            pace=getattr(self,'pace',0.0);written=0
            for i in range(0,len(frame),32 if pace else len(frame)):
                written+=self.transport.write(frame[i:i+(32 if pace else len(frame))])
                if pace:self.transport.flush();time.sleep(pace)
            if written!=len(frame):raise OSError('Short protocol write / disconnect')
            self.transport.flush()
            # Construction/open/drain time is not a device-response interval.
            # Other sends must not refresh RX freshness (e.g. lost PING replies).
            if kind=='HELLO':self.last_rx=time.monotonic()
            self.tx_sequence+=1
    def settle(self,quiet=1.5,limit=10.0):
        """Waits for the serial line to go quiet before HELLO. On macOS, opening the
        board's CH343 port can restart the board; a HELLO sent during its boot is
        lost. Boot output is captured unchanged; nothing is sent."""
        end=time.monotonic()+limit;last=time.monotonic()
        while time.monotonic()<end and time.monotonic()-last<quiet:
            chunk=self.transport.read(4096)
            if chunk:self.storage.capture(chunk);last=time.monotonic()
    def poll(self):
        if self.started_heartbeat:
            self.heartbeat.touch()
            if self.heartbeat.error:raise self.heartbeat.error
        if self.frames:return self.frames.popleft()
        chunk=self.transport.read(4096)
        if chunk:
            self.storage.capture(chunk);self.buffer.extend(chunk)
            while b'\n' in self.buffer:
                line,_,rest=self.buffer.partition(b'\n');self.buffer=bytearray(rest)
                if not line.startswith(b'@NMT1|'):continue  # Preserve unrelated SDK boot/log lines.
                kind,session,seq,payload=decode(line)
                if session!=self.session:continue
                if seq!=self.rx_sequence:raise ValueError('Missing, duplicate or out-of-order device frame')
                self.rx_sequence+=1;self.last_rx=time.monotonic();self.frames.append((kind,payload))
            if len(self.buffer)>1100:raise ValueError('Incomplete/overlong device frame')
        if self.frames:return self.frames.popleft()
        if time.monotonic()-self.last_rx>self.timeout:raise TimeoutError('Device data/heartbeat missing or disconnected')
        return None
    def wait(self,kind):
        deadline=time.monotonic()+self.timeout
        while time.monotonic()<deadline:
            frame=self.poll()
            if frame:
                if frame[0]=='ERROR':raise RuntimeError('Device rejected operation: '+frame[1].decode('ascii',errors='replace'))
                if frame[0]==kind:return frame[1]
        raise TimeoutError('Incomplete handshake / expected '+kind)
    def execute(self,*,start=False,recover=False):
        result=self.storage.result
        try:
            if start and recover:raise ValueError('Choose new run or recovery')
            self.send('HELLO','1');welcome=self.wait('WELCOME').decode('ascii').split('|')
            if welcome!=['REAL_NO_STIM',self.config['expected_elf_sha256']]:raise ValueError('Device mode/ELF identity mismatch; refusing arm')
            self.send('CONFIG',self.payload);proof=f'{zlib.crc32(self.payload):08x}'.encode()
            if self.wait('CONFIGURED')!=proof:raise ValueError('Configuration echo/proof mismatch')
            # All output files/config have been create-tested and fsync'd first.
            self.send('READY',proof)
            if self.wait('READYACK')!=b'disk_preflight_confirmed':raise ValueError('Logger ready handshake not acknowledged')
            self.heartbeat.start();self.started_heartbeat=True;result['pc_logger_ready']=True;self.storage.journal()
            if start:self.send('RUN','14')
            elif recover:self.send('EXPORT')
            begun=False;count=0;crc=0;record_started=None;last_data=None;terminal_since=None;requested_at=time.monotonic();prefix=bytearray()
            while True:
                now=time.monotonic()
                if last_data is not None and now-last_data>self.timeout:raise TimeoutError('Incomplete transfer: acquisition data stopped despite link heartbeat')
                if terminal_since is not None and not begun and now-terminal_since>self.timeout:raise TimeoutError('Device terminal but no transferable dataset; RAM may require cleanup/recovery')
                if start and not begun and record_started is None and now-requested_at>self.timeout:raise TimeoutError('Requested recording did not start')
                frame=self.poll()
                if not frame:continue
                kind,payload=frame
                if kind=='ERROR':raise RuntimeError('Device: '+payload.decode('ascii',errors='replace'))
                if kind=='STATUS':
                    fields=payload.decode('ascii').split('|')
                    if len(fields)!=7:raise ValueError('Malformed device status')
                    values=[int(x) for x in fields]
                    if values[0] not in range(5) or not 0<=values[1]<=30 or not 0<=values[2]<=120000 or any(x not in (0,1) for x in values[3:]):raise ValueError('Out-of-range device status')
                    if begun and values[0] not in (2,3,4):raise ValueError('Device state regressed during transfer')
                    result['device_reported_state']=values[0];result['device_completed']=values[0]==2
                    if values[0]==1 and record_started is None:record_started=time.monotonic()
                    if values[0] in (2,3,4) and terminal_since is None:terminal_since=time.monotonic()
                    if values[0]==1 and time.monotonic()-record_started>45:raise TimeoutError('Device recording exceeded bounded Test 14 duration')
                    result['last_device_status']=values
                elif kind=='CSVBEGIN':
                    if begun or payload.decode('ascii')!=self.config['run_id']:raise ValueError('Duplicate/wrong run transfer')
                    begun=True;last_data=time.monotonic()
                elif kind=='DATA':
                    if not begun:raise ValueError('Data before transfer start')
                    count+=len(payload)
                    if count>MAX_CSV:raise ValueError('CSV transfer exceeds bounded raw dataset')
                    self.storage.data(payload);crc=zlib.crc32(payload,crc);last_data=time.monotonic()
                    if len(prefix)<4096:
                        prefix.extend(payload[:4096-len(prefix)])
                        state=re.search(rb'(?:^|\n)meta,state,([234])\r?(?:\n|$)',prefix)
                        if state:result['device_reported_state']=int(state[1]);result['device_completed']=state[1]==b'2'
                elif kind=='DONE':
                    if not begun or payload!=f'{count}:{crc:08x}'.encode():raise ValueError('Incomplete transfer / end-to-end length or CRC mismatch')
                    result['device_transfer_complete']=True
                    self.heartbeat.touch();self.storage.finish(self.config,count,crc);self.heartbeat.touch()
                    if self.heartbeat.error:raise self.heartbeat.error
                    # Host save is asserted only after all data files are validated,
                    # fsync'd, closed and committed under their final names.
                    proof=f'{count}:{crc:08x}';self.last_rx=time.monotonic();deadline=self.last_rx+self.timeout;next_send=0
                    while time.monotonic()<deadline:
                        if time.monotonic()>=next_send:self.send('SAVED',proof);next_send=time.monotonic()+1
                        ack=self.poll()
                        if ack and ack[0]=='ERROR':raise RuntimeError('Device rejected durable-save proof')
                        if ack and ack[0]=='SAVEDACK':
                            if ack[1]!=proof.encode():raise ValueError('Save acknowledgment mismatch')
                            result['device_save_acknowledged']=True;return result
                    raise TimeoutError('CSV saved, but device save acknowledgment missing')
        except BaseException as error:
            result['error']=str(error)
            try:self.send('FAIL','host_logger_failed');self.send('STOP')
            except BaseException:pass
            raise
        finally:
            if self.started_heartbeat:self.heartbeat.close()
            result['pc_logger_ready']=False
            self.storage.close()
            result['logger_success']=result['host_saved'] and result['device_save_acknowledged'] and 'error' not in result and 'partial_file_sync_error' not in result
            try:self.storage.journal()
            except OSError as error:
                result['logger_success']=False
                result['journal_error']=str(error)
                print('Could not write final logger journal; existing raw/partial files retained:',error,file=__import__('sys').stderr)
            self.transport.close()


class LinkChecker(Logger):
    """Bounded transport check. No measurement configuration or recording verbs."""
    def __init__(self,transport,mode,elf,output,*,session=None,sync=os.fsync,timeout=3.0,interval=1.0):
        self.config=link_identity(mode,elf)
        self._initialize(transport,output,session,sync,timeout,1.0,check_link=True)
        self.interval=interval
        self.storage.result.update({'check_link':True,'connection_verified':False,
            'check_success':False,'test_configured':False,'recording_armed':False,'probes':[]})
    def send(self,kind,payload=b''):
        if kind not in ('HELLO','CHECK','CHECKEND'):raise ValueError('Link check cannot send recording/configuration commands')
        super().send(kind,payload)
    def execute(self,*,start=False,recover=False):
        result=self.storage.result;welcomed=False;ended=False
        try:
            if start or recover:raise ValueError('Link check cannot start or recover a run')
            self.send('HELLO','CHECK1')
            welcome=self.wait('WELCOME').decode('ascii').split('|')
            if welcome!=[self.config['mode'],self.config['expected_elf_sha256']]:raise ValueError('Device mode/ELF identity mismatch')
            result['actual_identity']={'mode':welcome[0],'elf_sha256':welcome[1]};welcomed=True
            for i in range(3):
                challenge=secrets.token_hex(16);started=time.monotonic()
                self.send('CHECK',challenge)
                if self.wait('CHECKACK')!=(challenge+'|NOT_CONFIGURED').encode():raise ValueError('Wrong link challenge or configured/armed response')
                result['probes'].append({'challenge':challenge,'round_trip_ms':(time.monotonic()-started)*1000})
                result['connection_verified']=True
                result['status']='PC connected — test not configured'
                self.storage.journal()
                if i==0:print(result['status'],flush=True)
                if i<2:time.sleep(self.interval)
            self.send('CHECKEND')
            if self.wait('CHECKCLOSED')!=b'NOT_CONFIGURED':raise ValueError('Check session close not acknowledged')
            ended=True
        except BaseException as error:
            result['error']=str(error) or type(error).__name__
            raise
        finally:
            # No FAIL/STOP/EXPORT or acquisition side effects on any check path.
            if welcomed and not ended:
                try:self.send('CHECKEND')
                except BaseException:pass
            result['status']='PC disconnected — test not configured'
            self.storage.close()
            try:self.transport.close();result['port_released']=True
            except OSError as error:result['port_released']=False;result['error']='Port close failed: '+str(error)
            result['check_success']=ended and result['port_released'] and 'error' not in result and 'partial_file_sync_error' not in result
            try:self.storage.journal()
            except OSError as error:
                result['check_success']=False;result['journal_error']=str(error)
                print('Connection evidence journal failed:',error,file=__import__('sys').stderr)
        return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',required=True);parser.add_argument('--config',type=Path);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--expected-mode',choices=['REAL_NO_STIM','DEMO']);parser.add_argument('--expected-elf')
    action=parser.add_mutually_exclusive_group();action.add_argument('--start',action='store_true');action.add_argument('--recover',action='store_true');action.add_argument('--check-link',action='store_true')
    args=parser.parse_args()
    if args.check_link:
        if args.config:parser.error('--check-link takes identity flags, not a measurement configuration')
        link_identity(args.expected_mode,args.expected_elf)
    else:
        if not args.config:parser.error('--config is required for recording/recovery')
        if args.expected_mode or args.expected_elf:parser.error('Identity flags require --check-link; recording identity belongs in --config')
        config=json.loads(args.config.read_text(encoding='utf8'));configuration(config)
    # No port enumeration, reset, bootloader, flashing or control-line toggling.
    import serial
    link=serial.Serial(port=None,baudrate=115200,timeout=0.1,write_timeout=2)
    link.dtr=False;link.rts=False;link.port=args.port
    logger=None;executing=False
    try:
        logger=LinkChecker(link,args.expected_mode,args.expected_elf,args.output) if args.check_link else Logger(link,config,args.output)
        link.open();executing=True;logger.pace=0.005
        if hasattr(logger,'settle'):logger.settle()
        # macOS (CH343 as CDC-ACM): host-to-board bytes are only forwarded while
        # DTR is asserted (measured 2026-12-03: no WELCOME with DTR off, WELCOME
        # with DTR on). DTR alone, RTS kept off, does not reset the board; it
        # only drives IO0, which is sampled at reset. Asserted after boot settles.
        link.dtr=True
        if hasattr(logger,'settle'):
            # The first line the board receives after boot is lost (measured
            # 2026-12-03: first HELLO unanswered, second answered). An empty line
            # is not a frame; the device discards it before the real HELLO.
            link.write(b'\n');link.flush();logger.settle(quiet=0.8,limit=3.0)
        result=logger.execute(start=args.start,recover=args.recover)
        print(json.dumps(result,indent=2))
        if args.check_link:return 0 if result['check_success'] else 1
        return 0 if result['device_completed'] and result['logger_success'] else 2
    except BaseException as error:
        if logger is not None and not executing:
            logger.storage.result['error']='Port open failed: '+str(error)
            logger.storage.close()
            try:logger.storage.journal()
            except OSError:pass
        raise
    finally:link.close()


if __name__=='__main__':raise SystemExit(main())
