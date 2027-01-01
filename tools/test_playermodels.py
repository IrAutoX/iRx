"""Validate iRx player MD2 exports against the licensed legacy source."""
from collections import Counter
from pathlib import Path
import math
import struct
import sys
ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "packages/models/playermodels"

def readmd2(path):
    data = path.read_bytes()
    h = struct.unpack_from("<17i", data)
    assert h[:2] == (844121161, 8)
    assert h[16] == len(data) and h[6] <= 2048 and h[8] <= 4096 and h[9] <= 16384
    assert h[4] == 40 + 4*h[6] and h[10] == 198
    return data, h

def pose(data, h, frame):
    o = h[14] + h[4]*frame
    scale = struct.unpack_from("<3f", data, o)
    offset = struct.unpack_from("<3f", data, o+12)
    name = data[o+24:o+40]
    verts = [tuple(q[k]*scale[k]+offset[k] for k in range(3)) for q in struct.iter_unpack("4B", data[o+40:o+h[4]])]
    bounds = tuple(min(v[k] for v in verts) for k in range(3)) + tuple(max(v[k] for v in verts) for k in range(3))
    return name, bounds

def canonical(t):
    return min(tuple(t[j:]+t[:j]) for j in range(3))

legacy, lh = readmd2(ROOT/"legacy/tris.md2")
for name, config in (("tris.md2", "md2.cfg"), ("tris2.md2", "md2_crime.cfg")):
    data, h = readmd2(ROOT/name)
    assert h[2:4] == (1024, 1024)
    expected = Counter()
    for row in struct.iter_unpack("<6H", data[h[13]:h[14]]):
        assert max(row[:3]) < h[6] and max(row[3:]) < h[7]
        expected[canonical(list(row[:3]))] += 1
    actual, expanded, offset = Counter(), {}, h[15]
    while True:
        n, = struct.unpack_from("<i", data, offset)
        offset += 4
        if n == 0: break
        strip = []
        for _ in range(abs(n)):
            key = struct.unpack_from("<ffi", data, offset)
            offset += 12
            assert 0 <= key[2] < h[6] and all(math.isfinite(x) for x in key[:2])
            expanded.setdefault(key, len(expanded))
            strip.append(key[2])
        for j in range(abs(n)-2):
            tri = [strip[0], strip[j+1], strip[j+2]] if n<0 else ([strip[j+1], strip[j], strip[j+2]] if j%2 else strip[j:j+3])
            actual[canonical(tri)] += 1
    assert offset == len(data) and actual == expected
    keys = list(expanded)
    tags = list(map(int, (ROOT/config).read_text().split("md2tag tag_head ")[1].split()))
    assert [keys[i][2] for i in tags] == [95, 97, 77, 77]
    for i in range(h[10]):
        a, ab = pose(data, h, i)
        b, bb = pose(legacy, lh, i)
        assert a == b and all(abs(x-y) < 1e-4 for x,y in zip(ab,bb)), (name, i)
    print(f"{name}: {h[8]} triangles, {h[10]} frames, bounds, GL stream and head tag passed")
