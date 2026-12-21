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

for buffers in (False,True):
    rows=[]
    for eye in (1,2):
        add("PrepCounts",eye,80,67,10,92,290,0 if buffers else 80)
        if buffers:
            for j,n in enumerate((256,14,10,10)):
                samples=(n+16)//17
                add("PrepUpload",eye|(j<<2),pair(n,samples),samples*3,3,pair(0,samples),0,0)
        else:
            add("PrepModel",eye,2,5,10,20,1,3)
            add("PrepModel",eye|4,1,2,3,5,0,0)
    add("PrepSummary",2+int(buffers),0,0,0,0,0,0)
    if not buffers:
        rows=[r._replace(frame=1) for r in rows]
    def prep(items):return list(report.prep_frames(items))
    first,second=prep(rows)
    assert first["early"]==67 and second["filter"]==1
    if buffers:
        assert second["first256_samples"]==16 and second["later_300to600ns"]==1
    else:
        assert first["matrix_gaps"]==1 and second["after_state"]==20
    for i,row in enumerate(rows):
        assert not prep(rows[:i]+rows[i+1:])
        assert not prep(rows+[row])
        for field in ("thread","frame","sequence","start"):
            assert not prep(rows[:i]+[row._replace(**{field:800})]+rows[i+1:])
    assert not prep([rows[0]._replace(cycles1=1000)]+rows[1:])
    assert not prep(rows[:-1]+[rows[-1]._replace(cycles0=9)])
    assert not prep([rows[0],rows[1]._replace(cpu1=0) if buffers else rows[1]._replace(cycles0=0)]+rows[2:])
    with contextlib.redirect_stdout(io.StringIO()) as output:
        report.describe_prep(rows[:-1]+[rows[-1]._replace(flags=rows[-1].flags|4)],10000000)
    assert "Eye 1" not in output.getvalue()
print("PASS paired prep rows, missing, duplicate, stale, wrong phase, invalid counts, scope exclusion")

# Two disjoint stages. Join, work and wait are already inside the effects time.
def phase(i,m,t,c):
    return T(4,"ScenePhase",7,(1<<16)|(m<<8)|i,21,8,200,200,0,0,0,0,t,c)
scene=[T(1,"Camera",7,1,21,8,95,99,20,30,0,0,0,0),
       T(2,"SceneCreate",7,0,22,8,201,205,541,555,0,0,0,0),
       phase(0,0,10,50),phase(1,0,90,450),phase(1,1,70,350),
       phase(1,2,30,220),phase(1,3,35,10),
       T(9,"SceneGap",7,0x7fe,21,8,100,200,40,540,0,0,2,5)]
def decode_scene(data):
    return list(report.scene_frames(data,10000))
one,=decode_scene(scene)
assert one["gap_ms"]==10 and one["effects_ms"]==9 and one["effects_join_ms"]==7
assert one["effects_work_cycles"]==220 and one["effects_wait_ms"]==3.5
assert one["unmatched"]==2 and one["outside_ms"]==0.2
def view(k,flags):
    return scene[0]._replace(kind=k,thread=99,flags=flags)
pair=[view("SceneLock",0),view("SceneDraw",1),view("SceneLock",0),view("SceneDraw",2),view("Offer",259)]
assert decode_scene(scene+pair)[0]["ordinary"] and not one["ordinary"]
assert not decode_scene(scene+pair+[view("SceneLock",1)])[0]["ordinary"]
assert not decode_scene(scene+pair[:-1]+[view("Offer",259|65536)])[0]["ordinary"]
assert not decode_scene(scene+pair[1:])[0]["ordinary"]
for i in range(len(scene)):
    assert not decode_scene(scene[:i]+scene[i+1:])
for i in range(2,len(scene)-1):
    for field in ("sequence","frame","thread","end","a","b"):
        assert not decode_scene(scene[:i]+[scene[i]._replace(**{field:888})]+scene[i+1:])
assert not decode_scene(scene[:-2]+[scene[4],scene[-1]])
assert not decode_scene([scene[0]._replace(flags=3),*scene[1:]])
assert not decode_scene(scene[:-1]+[scene[0]._replace(kind="Stop"),scene[-1]])
assert not decode_scene(scene[:-1]+[scene[-1]._replace(flags=0x800007fe)])
partial=scene[:-1]+[scene[-1]._replace(flags=0x3fe)]
assert decode_scene(partial)[0]["effects_wait_ms"] is None
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)/"scene.csv"
    report.export_scene(path,{"complete":scene,"lost":scene[1:],"partial":partial},10000)
    with path.open(newline="") as f:
        a,b=csv.DictReader(f)
        assert a["effects_wait_ms"]=="3.5" and b["effects_wait_ms"]==""
print("PASS scene accounting, nested job timing, scope, missing clocks and rows, switched logs, corrupt groups and CSV")
