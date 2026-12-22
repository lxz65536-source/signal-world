"""Independent sparse-coordinate implementation for examining discovered rules."""
from collections import Counter
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parent


def first(seed):
    mask = 0xffffffff
    def u():
        nonlocal seed
        seed = (seed + 0x6D2B79F5) & mask
        t = ((seed ^ (seed >> 15)) * (seed | 1)) & mask
        t ^= (t + ((t ^ (t >> 7)) * (t | 61))) & mask
        return (t ^ (t >> 14)) / 2**32
    side = 3 + int(4*u())
    density = .2 + .6*u()
    return {(x, y): 1 if u() < .5 else -1 for y in range(side)
            for x in range(side) if u() < density}


def evolve(cells, rule):
    diag, self, lo, hi, hold = rule
    field = Counter()
    for (x, y), s in cells.items():
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                w = (self, 2, diag)[abs(dx)+abs(dy)]
                field[x+dx, y+dy] += w*s
    return {pos: 1 if v > 0 else -1 for pos, v in field.items()
            if max(1, lo-hold*(pos in cells)) <= abs(v) <= hi}


def draw(cells):
    if not cells:
        return '∅'
    xx, yy = zip(*cells)
    return '\n'.join(''.join({0:'.', 1:'+', -1:'-'}[cells.get((x,y),0)]
                             for x in range(min(xx), max(xx)+1))
                     for y in range(min(yy), max(yy)+1))


def offsets(p, q, check_gap=True):
    if not p or not q or len(q) % len(p):
        return []
    x, y = min(p)
    shifts = []
    left = dict(q)
    while left:
        u, v = min(left)
        a, b = u-x, v-y
        for (i,j), s in p.items():
            if left.pop((i+a,j+b), 0) != s:
                return []
        if check_gap and any((i+a+dx, j+b+dy) in left for i,j in p
                             for dx in (-1,0,1) for dy in (-1,0,1)):
            return []
        shifts.append((a,b))
    return shifts


def hits(name='field-search.csv'):
    with (ROOT/'results'/name).open(encoding='utf8') as f:
        for row in csv.reader(f):
            if row[0] == 'hit':
                rule = tuple(map(int,row[1:6]))
                seed, start, end, n, mixed, k = map(int,row[6:12])
                p = {(x,y):s for x,y,s in (map(int,a.split(':')) for a in row[12].split())}
                yield rule, seed, start, end-start, p, k


def trajectory(rule, seed, ticks, max_cells=None):
    cell = first(seed)
    yield cell
    for _ in range(ticks):
        cell = evolve(cell, rule)
        yield cell
        if max_cells and len(cell)>max_cells:
            break


if __name__ == '__main__':
    import sys
    if len(sys.argv) > 1:
        a = list(map(int, sys.argv[1:]))
        for t, p in enumerate(trajectory(a[:5],a[5],a[6])):
            print(t,len(p))
            print(draw(p))
    else:
        for name in ['field-search.csv','field-all-hits.csv']:
            for r,seed,s,d,p,k in hits(name):
                frames = list(trajectory(r,seed,s+d))
                assert offsets(p,frames[s]) and len(offsets(p,frames[s+d]))==k
        print('All archived candidates match.')
