"""Extract one complete Test 14 CSV export from an already captured text file.

Offline only: never opens a serial port. Failed/cancelled runs remain evidence.
"""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path

# Reduced from the plan's 30 for lack of time (docs/VERIFICATION_SAMPLE_SIZE.md).
# Must match verification::Test14::kWindows in the firmware.
WINDOWS = 5


def extract(text):
    lines=text.splitlines()
    starts=[i for i,line in enumerate(lines) if line=='NMT_TEST14_BEGIN']
    ends=[i for i,line in enumerate(lines) if line=='NMT_TEST14_END']
    if len(starts)!=1 or len(ends)!=1 or starts[0]>=ends[0]:
        raise ValueError('Require exactly one complete BEGIN/END export; isolate the intended capture first')
    body='\n'.join(lines[starts[0]+1:ends[0]])
    rows = list(csv.reader(io.StringIO(body.strip())))
    metadata = {}; samples=[]; windows=[]; preview=[]
    for row in rows:
        if not row: continue
        if row[0]=='meta':
            if len(row)!=3 or row[1] in metadata: raise ValueError('Malformed/duplicate metadata')
            metadata[row[1]]=row[2]
        elif row[0]=='sample':
            if len(row)!=4: raise ValueError('Malformed sample')
            samples.append(row[1:])
        elif row[0]=='window':
            if len(row)!=8: raise ValueError('Malformed window')
            windows.append(row[1:])
        elif row[0]=='preview': preview.append(row)
        elif row[0] not in ('sample_header','window_header'): raise ValueError('Unexpected export content')
    for key in ('schema','firmware','plan_sha256','reference_mv_pp','uncertainty_mv_pp','state','cleanup_ok','formal_verification'):
        if key not in metadata: raise ValueError('Missing metadata: '+key)
    if metadata['schema']!='1' or metadata['formal_verification']!='NOT_ASSESSED': raise ValueError('Unsupported schema/verification claim')
    if 'windows' in metadata and metadata['windows']!=str(WINDOWS): raise ValueError('Export recorded with a different window count')
    if metadata['state']=='2' and (len(windows)!=WINDOWS or not samples): raise ValueError('Incomplete dataset labelled complete')
    if metadata['state'] not in ('2','3','4'): raise ValueError('Export is not a terminal recording state')
    reference=float(metadata['reference_mv_pp']);uncertainty=float(metadata['uncertainty_mv_pp'])
    if not math.isfinite(reference) or reference<=0 or not math.isfinite(uncertainty) or uncertainty<0:
        raise ValueError('Invalid reference metadata')
    parsed=[]
    for row in samples:
        index,us,mv=int(row[0]),int(row[1]),float(row[2])
        if parsed and (index!=((parsed[-1][0]+1)&0xffffffff) or us<parsed[-1][1]):
            raise ValueError('Noncontiguous sample index or timestamp')
        parsed.append((index,us,mv))
    previous_end=None
    for i,row in enumerate(windows):
        number,start,end,count,rate=int(row[0]),int(row[1]),int(row[2]),int(row[3]),float(row[4])
        pp,error=float(row[5]),float(row[6])
        if number!=i+1 or end-start!=1000000 or (previous_end is not None and start!=previous_end):
            raise ValueError('Noncontiguous one-second windows')
        values=[v for _,t,v in parsed if start<=t<end]
        if len(values)!=count or count<2 or rate!=count or not all(math.isfinite(v) for v in values):
            raise ValueError('Missing/invalid samples in completed window')
        actual=max(values)-min(values)
        if not math.isfinite(pp) or not math.isfinite(error) or abs(pp-actual)>1e-5 or abs(error-100*(actual-reference)/reference)>1e-4:
            raise ValueError('Window result differs from raw data')
        previous_end=end
    if metadata['state']=='2':
        if metadata['cleanup_ok']!='1' or sum(int(w[3]) for w in windows)!=len(parsed):
            raise ValueError('Complete export has failed cleanup or unassigned raw data')
    if 'raw_sample_count' in metadata and int(metadata['raw_sample_count'])!=len(parsed):
        raise ValueError('Raw sample count differs from metadata')
    return metadata,samples,windows,preview


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args()
    data=args.capture.read_bytes();meta,samples,windows,preview=extract(data.decode('utf-8-sig'))
    args.output.mkdir(parents=True,exist_ok=False)
    for name,header,rows in (
        ('samples.csv',['index','read_time_us','input_mv'],samples),
        ('windows.csv',['number','start_us','end_us','samples','rate_sps','p2p_mv','signed_relative_error_pct_preview'],windows)):
        with (args.output/name).open('w',newline='',encoding='utf-8') as f:
            writer=csv.writer(f);writer.writerow(header);writer.writerows(rows)
    meta['capture_sha256']=hashlib.sha256(data).hexdigest();meta['preview_rows']=preview
    (args.output/'metadata.json').write_text(json.dumps(meta,indent=2)+'\n',encoding='utf-8')
    print(f'Saved {len(samples)} samples and {len(windows)} windows. Formal verification: NOT_ASSESSED.')


if __name__=='__main__': main()
