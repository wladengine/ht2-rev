"""Compare two captures from the same executable to their known font controls."""
import argparse
import json
from pathlib import Path

from PIL import ImageChops

from check_lcd import frame, ink


def check(stock, enhanced, off, on, width):
    size = width, width * 3 // 4
    offset = (size[1] - 600) // 2
    x = {800: 340, 1600: 739}[width]
    reports = [json.loads((p / 'result.json').read_text()) for p in (off, on)]
    if reports[0]['exe'] != reports[1]['exe'] or reports[0]['profile'] != reports[1]['profile']:
        raise ValueError("The toggle pair must use the same executable and copied save")
    if reports[0]['cfg'] == reports[1]['cfg']:
        raise ValueError("The toggle pair uses identical settings")
    cells = [('orders', (57, 177 + offset, 122, 196 + offset)),
             ('orders', (57, 309 + offset, 122, 328 + offset)),
             ('company', (19, 305 + offset, 88, 324 + offset)),
             ('info', (18, 420 + offset, 173, 539 + offset))]
    for control, capture in ((stock, off), (enhanced, on)):
        for panel, box in cells:
            a, b = (frame(p, panel, size).crop(box) for p in (control, capture))
            if ImageChops.difference(a, b).getbbox():
                raise ValueError(f'{width}: {capture.name} differs from {control.name} in {panel} at {box}')
    tones = [ink(frame(p, 'hud', size), x)[1] for p in (off, on)]
    if tones[0] or tones[1] < 16:
        raise ValueError(f'{width}: unexpected coverage of the speed digit {tones}')
    if width == 1600 and [r['ordersFontDebug'][0] for r in reports] != [0, 1]:
        raise ValueError("Unexpected F2 alpha atlas selection")
    print(f'{width} × {size[1]}: both font controls match, speed digit partial pixels {tones}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('width', type=int, choices=(800, 1600))
    for arg in ('stock', 'enhanced', 'off', 'on'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    check(args.stock, args.enhanced, args.off, args.on, args.width)
