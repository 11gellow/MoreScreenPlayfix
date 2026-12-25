import unittest
from analyze import classify


class WindowDrift(unittest.TestCase):
    def test_cases(self):
        initial = dict(monitor='m2', state='normal', x=2520, y=213, rel_x=600, rel_y=176,
                       w=1080, h=720, screen_w=1680, screen_h=1050, dpi=96)
        target = dict(w=1680, h=1050, dpi=96)
        old = dict(initial, rel_x=1240)
        moved = dict(initial, x=1880)
        for samples, expected in [
            ([old], 'old-coordinates'), ([moved], 'followed'), ([old, moved], 'recovered'),
            ([dict(moved, monitor='m3')], 'changed-screen'), ([None], 'unavailable'),
            ([dict(moved, w=800)], 'resized'), ([dict(moved, state='max')], 'state-change'),
            ([dict(moved, x=1900, rel_x=620)], 'relative-drift')
        ]:
            with self.subTest(expected):
                self.assertEqual(classify(initial, samples, target, (-640, 0)), expected)
        self.assertEqual(classify(initial, [moved], dict(target, dpi=144), (-640, 0)), 'mode-change')

    def test_round_trip(self):
        from tempfile import TemporaryDirectory
        from pathlib import Path
        from analyze import analyze
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'displays.csv').write_text(
                'layout,monitor,x,y,w,h,dpi,primary\n1,m2,1920,37,1680,1050,96,0\n'
                '2,m2,1280,37,1680,1050,96,0\n3,m2,1920,37,1680,1050,96,0\n')
            (root/'frames.csv').write_text(
                'frame,ms,local,layout,windows,scan_ms\n1,0,a,1,1,1\n2,100,b,2,1,1\n'
                '3,500,c,2,1,1\n4,6000,d,3,1,1\n')
            (root/'windows.csv').write_text(
                'frame,hwnd,pid,app,state,monitor,x,y,w,h,rel_x,rel_y\n'
                '1,42,2,test,normal,m2,2520,213,1080,720,600,176\n'
                '2,42,2,test,normal,m2,2520,213,1080,720,1240,176\n'
                '3,42,2,test,normal,m2,1880,213,1080,720,600,176\n'
                '4,42,2,test,normal,m2,1880,213,1080,720,-40,176\n')
            a, b = analyze(root)
            self.assertEqual((a['result'], a['peak_dx'], a['relative_dx']), ('recovered',640,0))
            self.assertEqual((b['result'], b['relative_dx']), ('old-coordinates',-640))
