import pathlib,sys,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from survey_course_gpu import parse,courses
class SurveyTest(unittest.TestCase):
 def text(self):
  rows=['PROFILE_CONFIG width=1536 height=1536 msaa=0 frames=16 views=12 eyes=2']
  for v in range(12):
   for a in range(2):rows.append(f'PROFILE model=115 view={v} authored={a} draws=10 triangles=100 transparent_draws=2 samples=16 disjoint=0 skipped=0 gpu_mean_ms={1+a} gpu_p95_ms={2+a+v} gpu_max_ms=20 submit_mean_ms=1 ground_hit=1')
  return '\n'.join(rows)
 def test_catalog_and_authored_weighting(self):
  self.assertEqual(len(courses()),25);r=parse(self.text(),115);self.assertTrue(r['usable']);self.assertEqual(r['authored']['samples'],192);self.assertEqual(r['authored']['weightedGpuMeanMs'],2);self.assertEqual(r['authored']['worstViewGpuP95Ms'],14);self.assertEqual(r['authored']['worstView'],11)
 def test_incomplete_or_wrong_course(self):
  with self.assertRaises(ValueError):parse(self.text().rsplit('\n',1)[0],115)
  with self.assertRaises(ValueError):parse(self.text(),1)
 def test_disjoint_and_missing_gpu_samples(self):
  self.assertFalse(parse(self.text().replace('disjoint=0','disjoint=1'),115)['usable'])
  self.assertFalse(parse(self.text().replace('samples=16','samples=0'),115)['usable'])
if __name__=='__main__':unittest.main()
