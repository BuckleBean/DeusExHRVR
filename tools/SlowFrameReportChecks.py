"""Exercise missing, duplicated and partial draw groups without game data."""
import io, contextlib, csv, tempfile
from pathlib import Path
import SlowFrameReport as report

T=report.Record
rows=[]
def add(kind,flags,*args):
    rows.append(T(len(rows)+1,kind,9,flags,5,50,100,100,*args))
def pair(a,b):return (b<<32)|a
add('Offer',259,0,0,0,0,0,0)
for eye in (1,2):
    add('DrawWork',eye,pair(60,15),pair(55,61),pair(56,8),pair(3,2),pair(2,12),3000)
    add('DrawTime',eye,100,400,290,200,pair(3,4),3)
    add('BufferWork',eye,pair(10,1),pair(1,8),pair(6,2),pair(3,10),pair(8,0),1200)
add('BufferGroup',0,0,0,0,0,4,200)
add('BufferGroup',7,0,0,0,0,16,2200)
add('DrawSummary',1,0,0,0,0,6,129)
def decode(rr):return list(report.detail_frames(rr,10_000_000))
d,=decode(rows)
assert d['observer'] and not d['capture']
assert d['groups']['eye1']['skin_bytes']==8*2688
assert d['groups']['eye2']['instance_bytes']==6*128
assert d['groups']['eye2']['resources']==3 and d['groups']['eye1']['samplers']==2
for i in range(1,len(rows)):
    assert not decode(rows[:i]+rows[i+1:])
    assert not decode(rows+[rows[i]])
    for field in ['thread','frame','sequence','start']:
        assert not decode(rows[:i]+[rows[i]._replace(**{field:999})]+rows[i+1:])
assert not decode(rows[:-1]+[rows[-1]._replace(flags=3)])
assert not decode(rows[:-2]+[rows[-2]._replace(b=2201),rows[-1]])
with contextlib.redirect_stdout(io.StringIO()) as dest:
    report.describe_detail(rows,10_000_000)
assert 'selection' in dest.getvalue() and 'skin=8.0/21504' in dest.getvalue()
with contextlib.redirect_stdout(io.StringIO()) as dest:
    report.describe_detail(rows[:-1]+[rows[-1]._replace(flags=5)],10_000_000)
assert 'selection' not in dest.getvalue()
with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    f=Path(tmp)/'test.csv'
    report.export_detail(f,{'rolling0':rows},10_000_000)
    with f.open(newline='') as fp:a,b=csv.DictReader(fp)
    assert a['frame_mixed_ticks']=='2200' and b['frame_mixed_ticks']==''
    try:report.export_detail(f,{'rolling0':rows},10_000_000)
    except FileExistsError:pass
    else:raise AssertionError('overwrote an existing export')
print('PASS slot widths, mixed costs, incomplete, duplicated, stale, flagged, capture exclusion and CSV')

# 8 small + 48 large. Two large calls deliberately have no native origin.
legacy = rows[:]
summary = rows.pop()
for eye in (1,2):
    add("DrawPaths", eye, 6 | (16<<16), 0, 2, 30<<16, 0, 0)
sites = pair(47, 22 | (32<<16))
rows.append(summary._replace(flags=9,cycles1=sites,cpu0=sites,serial=len(rows)+1))
f, = decode(rows)
for eye in ("eye1","eye2"):
    g=f["groups"][eye]
    assert (g["selector_misses"], g["model_states"], g["terrain_states"]) == (47,22,32)
    assert (g["model_depth_write_small"], g["terrain_equal_read_large"]) == (6,30)
    assert (g["unpaired_small"],g["unpaired_large"]) == (0,2)
assert not decode(rows[:-2]+rows[-1:])
assert not decode(rows+[rows[-2]])
assert not decode(rows[:-2]+[rows[-2]._replace(cycles0=9),rows[-1]])
assert not decode(rows[:-1]+[rows[-1]._replace(cycles1=pair(61,0))])
assert not decode(rows[:-1]+[rows[-1]._replace(flags=11)])
with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
    f=Path(tmp)/'paths.csv'
    report.export_detail(f,{'comparison':legacy,'saved0':rows},10_000_000)
    with f.open(newline='') as fp: old,_,new,_ = csv.DictReader(fp)
    assert old["model_depth_write_small"]=="" and new["unpaired_large"]=="2"
print("PASS path totals, unavailable origins, corrupt rows and mixed-generation CSV")
