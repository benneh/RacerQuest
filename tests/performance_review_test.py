"""Prevent stale/menu/loading/device-gap intervals from becoming performance evidence."""
import pathlib,sys,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from review_performance import summarize
def frame(t,pid=10,extra=''):
    return f'{t:.3f} {pid} 11 I RacerQuest: FRAME_STATS fps=120 cpu_work_ms=3 refresh=120 loaded=1 menu=0 focused=1 driving=1 field=1 timed=1 race_state=1 race_time={t} {extra}'
def gpu(t,extra=''):
    return f'{t:.3f} 10 11 I RacerQuest: GPU_STATS samples=120 mean_ms=4 p95_ms=5 max_ms=6 scale=.85 disjoint=0 {extra}'
class PerformanceReviewTest(unittest.TestCase):
    def test_valid_and_stale_pid(self):
        result=summarize('\n'.join([frame(1),gpu(3),frame(3),frame(5,99)]),10)
        row=result['rates'][0]
        self.assertEqual(row['active_race_seconds'],2)
        self.assertEqual(row['valid_gpu_intervals'],1)
        self.assertFalse(row['at_least_three_minutes_sampled'])
    def test_pause_load_and_gap(self):
        lines=[frame(1),frame(3,extra='menu=1'),frame(5),frame(7,extra='loaded=0'),frame(9),frame(30)]
        self.assertEqual(summarize('\n'.join(lines))['rates'],[])
    def test_disjoint_and_refresh_change(self):
        lines=[frame(1),gpu(3,'disjoint=1'),frame(3),frame(5,extra='refresh=90')]
        row=summarize('\n'.join(lines))['rates'][0]
        self.assertEqual(row['active_race_seconds'],2)
        self.assertEqual(row['valid_gpu_intervals'],0)
    def test_no_live_evidence(self):
        self.assertEqual(summarize('')['status'],'no_eligible_race_intervals')
    def test_countdown_results_and_reset(self):
        for extra in ('race_state=0', 'race_state=2', 'timed=0', 'race_time=0', 'race_time=1'):
            self.assertEqual(summarize('\n'.join([frame(1), frame(3, extra=extra)]))['rates'], [])
    def test_legacy_rows_without_race_state_are_not_active_evidence(self):
        lines = '\n'.join([frame(1), frame(3)]).replace('race_state=1 ', '')
        self.assertEqual(summarize(lines)['rates'], [])
    def test_scene_coverage_excludes_transitions(self):
        lines=[frame(1,extra='model=115 pilot=0 mirror=0'),
               frame(3,extra='model=115 pilot=0 mirror=0'),
               frame(5,extra='model=115 pilot=0 mirror=1'),
               frame(7,extra='model=115 pilot=0 mirror=1'),
               frame(9,extra='model=116 pilot=8 mirror=1'),
               frame(11,extra='model=116 pilot=8 mirror=1')]
        result=summarize('\n'.join(lines))
        self.assertEqual(result['rates'][0]['active_race_seconds'],6)
        self.assertEqual([(r['model'],r['pilot'],r['mirror'],r['active_race_seconds'])
                         for r in result['scene_coverage']],
                         [(115,0,0,2),(115,0,1,2),(116,8,1,2)])
        self.assertEqual(result['unclassified_intervals'],0)
    def test_legacy_scene_not_invented(self):
        result=summarize('\n'.join([frame(1),frame(3)]))
        self.assertEqual(result['scene_coverage'],[])
        self.assertEqual(result['unclassified_intervals'],1)
    def test_enhancement_profiles_are_tracked_separately(self):
        enabled='enh=1 shadow=1 scenery=1 rival_anim=1 rival_detail=1 race_view=0'
        original='enh=0 shadow=0 scenery=0 rival_anim=0 rival_detail=0 race_view=0'
        lines=[frame(1,extra=enabled),frame(3,extra=enabled),frame(5,extra=original),frame(7,extra=original)]
        result=summarize('\n'.join(lines))
        self.assertEqual([(r['enh'],r['active_race_seconds']) for r in result['enhancement_coverage']],
                         [(0,2),(1,2)])
        self.assertEqual(result['unclassified_enhancement_intervals'],0)
if __name__=='__main__':unittest.main()
