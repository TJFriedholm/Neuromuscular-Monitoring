import importlib.util
from pathlib import Path
import unittest

spec=importlib.util.spec_from_file_location('extract_test14',Path(__file__).resolve().parents[1]/'tools/extract_test14.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)


def capture():
    lines=['NMT_TEST14_BEGIN','meta,schema,1','meta,firmware,elf','meta,plan_sha256,plan',
           'meta,reference_mv_pp,1','meta,uncertainty_mv_pp,0.01','meta,state,2',
           'meta,cleanup_ok,1','meta,formal_verification,NOT_ASSESSED']
    for i in range(5):
        lines.extend([f'sample,{2*i},{i*1000000},-0.5',f'sample,{2*i+1},{i*1000000+1},0.5'])
    for i in range(5):lines.append(f'window,{i+1},{i*1000000},{(i+1)*1000000},2,2,1,0')
    return '\n'.join(lines+['NMT_TEST14_END'])


class ExportIntegrity(unittest.TestCase):
    def test_roundtrip_synthetic_complete_capture(self):
        metadata,samples,windows,_=module.extract(capture())
        self.assertEqual('NOT_ASSESSED',metadata['formal_verification']);self.assertEqual(10,len(samples));self.assertEqual(5,len(windows))

    def test_marker_text_inside_metadata_is_not_a_second_export(self):
        text=capture().replace('meta,firmware,elf','meta,firmware,elf\nmeta,setup_ids,"run,NMT_TEST14_END"')
        self.assertEqual('run,NMT_TEST14_END',module.extract(text)[0]['setup_ids'])

    def test_failed_start_before_any_sample_keeps_reference_metadata(self):
        text=capture().replace('meta,state,2','meta,state,3')
        text='\n'.join(line for line in text.splitlines() if not line.startswith(('sample,','window,')))
        meta,samples,windows,_=module.extract(text)
        self.assertEqual('1',meta['reference_mv_pp']);self.assertEqual([],samples);self.assertEqual([],windows)

    def test_truncation_duplicate_exports_and_partial_complete_rejected(self):
        for text in (capture().replace('NMT_TEST14_END',''),capture()+capture(),capture().replace('window,5,4000000,5000000,2,2,1,0','')):
            with self.subTest(text=text[-60:]),self.assertRaises(ValueError):module.extract(text)

    def test_corrupt_raw_data_windows_or_cleanup_rejected(self):
        for before,after in [('sample,1,1,0.5','sample,2,1,0.5'),('sample,1,1,0.5','sample,1,1,nan'),('2,2,1,0','2,2,2,0'),('meta,cleanup_ok,1','meta,cleanup_ok,0')]:
            with self.subTest(before=before),self.assertRaises(ValueError):module.extract(capture().replace(before,after))

    def test_export_recorded_with_another_window_count_rejected(self):
        with self.assertRaises(ValueError):
            module.extract(capture().replace('meta,state,2','meta,windows,30\nmeta,state,2'))
        module.extract(capture().replace('meta,state,2','meta,windows,5\nmeta,state,2'))

    def test_cancelled_partial_dataset_is_preserved_as_not_assessed(self):
        text=capture().replace('meta,state,2','meta,state,4')
        lines=[line for line in text.splitlines() if not
               (line.startswith('sample,') and int(line.split(',')[1])>=4) and not
               (line.startswith('window,') and int(line.split(',')[1])>2)]
        meta,samples,windows,_=module.extract('\n'.join(lines))
        self.assertEqual('4',meta['state']);self.assertEqual(4,len(samples));self.assertEqual(2,len(windows))


if __name__=='__main__':unittest.main(verbosity=2)
