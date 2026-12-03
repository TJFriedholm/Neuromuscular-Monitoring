"""Build/audit/archive the explicit bench target offline; never flash or open a port."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
from datetime import datetime, timezone
from validate_builds import ROOT, tool_environment, verify_binary
from bench_evidence import load_calibration


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--mode',choices=('stim','no-stim'),required=True)
    p.add_argument('--calibration',type=Path)
    args=p.parse_args()
    if args.calibration:
        if args.mode!='stim':p.error('NO-STIM cannot import stimulation calibration')
        load_calibration(args.calibration)
    tools=Path(r'C:\Espressif\tools')
    idf=Path(r'C:\Users\u1432119\.espressif\v5.5.5\esp-idf')
    env=tool_environment(idf,tools)
    build=ROOT/'bench'/('build-stim' if args.mode=='stim' else 'build-readiness-no-stim')
    folder=ROOT/'validation/stimulation-readiness'/datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')/args.mode
    folder.mkdir(parents=True,exist_ok=False)
    cmake=tools/'cmake/3.30.2/bin/cmake.exe'
    python=tools/'python/v5.5.5/venv/Scripts/python.exe'
    configure=[str(cmake),'-G','Ninja','-S',str(ROOT/'bench'),'-B',str(build),
        f'-DPYTHON={python.as_posix()}','-DESP_PLATFORM=1','-DCCACHE_ENABLE=0','-DIDF_TARGET=esp32p4',
        f'-DSDKCONFIG={(build/"sdkconfig").as_posix()}',
        '-DNMT_BENCH_STIM='+('ON' if args.mode=='stim' else 'OFF'),'-DNMT_EMG_TIMING=OFF',
        '-DNMT_CURRENT_CALIBRATION='+(args.calibration.resolve().as_posix() if args.calibration else '')]
    commands=[configure,[str(cmake),'--build',str(build),'--parallel','4']]
    report=dict(mode=args.mode,success=False,commands=commands,calibration='UNAVAILABLE',
                no_hardware_access=True,artifact_files={})
    try:
        with (folder/'build.log').open('w',encoding='utf8') as log:
            for command in commands:
                log.write(json.dumps(command)+'\n');log.flush()
                subprocess.run(command,env=env,cwd=ROOT,stdin=subprocess.DEVNULL,stdout=log,
                               stderr=subprocess.STDOUT,check=True,timeout=1200)
        if args.mode=='no-stim':report['audit']=verify_binary(build,'bench',env)
        else:
            compile=json.loads((build/'compile_commands.json').read_text())
            main=[x for x in compile if x['file'].replace('\\','/').endswith('/bench_main.cpp')]
            if len(main)!=1 or '-DNMT_BENCH_STIM=1' not in main[0]['command']:
                raise ValueError('missing compiled opt-in bench identity')
            desc=json.loads((build/'project_description.json').read_text())
            if 'shield_stimulation' not in desc['build_components']:raise ValueError('missing stimulation drivers')
            for forbidden in ('ui','sim_device','hal_mock','correction','calib','verification'):
                if forbidden in desc['build_components']:raise ValueError('unexpected component '+forbidden)
            report['audit']=dict(explicit_stimulation_bench=True,code_cap=21,
                                 components=desc['build_components'],clinical_and_ui_excluded=True)
            if args.calibration:report['calibration']=load_calibration(args.calibration)[2]
        files=['nmt_bench.bin','nmt_bench.elf','sdkconfig','config/sdkconfig.h','CMakeCache.txt',
               'compile_commands.json','project_description.json','flasher_args.json',
               'partition_table/partition-table.bin','bootloader/bootloader.bin']
        if args.mode=='stim':files+=['generated/nmt_bench_calibration.hpp']
        for relative in files:
            source=build/relative;dest=folder/relative;dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(source,dest)
            sha=hashlib.sha256(source.read_bytes()).hexdigest()
            if hashlib.sha256(dest.read_bytes()).hexdigest()!=sha:raise OSError('archive mismatch')
            report['artifact_files'][relative]=dict(bytes=source.stat().st_size,sha256=sha)
        report['success']=True
    except Exception as exc:report['error']=str(exc)
    (folder/'result.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(result=str(folder/'result.json'),success=report['success'],error=report.get('error'))),flush=True)
    return 0 if report['success'] else 1


if __name__=='__main__':raise SystemExit(main())
