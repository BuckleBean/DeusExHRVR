"""Run with the file emitted by LoopTimingChecks. No game process required."""
import csv
import io
import contextlib
from pathlib import Path
import sys
import tempfile
import SlowFrameReport as raw
from LoopTimingReport import ALL, loop_frames, loop_report

header, banks = raw.read(Path(sys.argv[1]))
hz = header["hz"]
rows = banks["rolling0"]
def run(data):
    return list(loop_frames(data, hz))
valid = run(rows)
assert len(valid) == 64 and all(x["coverage"] == ALL and x["split"] for x in valid)
matched = 0
for i, x in enumerate(valid, 1):
    assert x["sequence"] == i
    assert abs(sum(v for k,v in x.items() if k.startswith("split_")) - x["measured_ms"]) < 1e-6
    assert abs(x["dispatch_ms"]+x["draw_to_camera_ms"]-x["tail_ms"]) < 1e-6
    assert x["resource_fence_n"] == x["present_fence_n"] == x["job_wait_n"] == 1
    assert x["submit_ms"] >= x["present_fence_ms"]+x["resource_fence_ms"]
    eye = "eye1_" if i%2 else "eye2_"
    other = "eye2_" if i%2 else "eye1_"
    assert x[other+"pending_n"] == x[other+"queue_n"] == 0
    assert x[eye+"pending_n"] == 2 and x[eye+"queue_n"] == 1
    assert x[eye+"pending_ticket"] == x[eye+"queue_ticket"]
    assert x[eye+"queue_build_kind"] == ("vertex" if i%2 else "pixel")
    assert x[eye+"queue_build_ms"] > 3.0
    assert x[eye+"pending_ms"] <= x[eye+"ms"]
    if x.get(eye+"pending_build_overlap_ms",0)>2:
        matched += 1
assert matched >= 48
print("PASS 64 reconciled windows with alternating eyes and real worker. Long overlapping waits", matched)

def pick(kind, field=None):
    return next(x for x in rows if x.kind == kind and x.sequence==1 and (not field or field(x)))
def edit(target, **kw):
    return [x._replace(**kw) if x is target else x for x in rows]
def rejected(v):
    assert all(x["sequence"]!=1 for x in run(v))
for k in ("LoopGap","LoopPhase","Camera","Offer","SceneLock","SceneDraw","SceneCreate","ResourceEye","ResourceCost"):
    r = pick(k)
    rejected([x for x in rows if x is not r])
    rejected([*rows, r])
rejected(edit(pick("SceneLock"),flags=1))
rejected(edit(pick("Camera"),flags=3))
rejected(edit(pick("Offer"),flags=259+65536))
rejected(edit(pick("LoopPhase"),flags=0))
rejected(edit(pick("LoopGap"),flags=0x80000000))
rejected(edit(pick("ResourceEye"),b=999))
rejected(edit(pick("ResourceCost"),cycles0=2**60))
rejected(edit(pick("ResourceCost"),thread=9))
rejected(edit(pick("SceneCreate"),thread=9))
rejected([*rows,pick("LoopGap")._replace(kind="Stop")])
partial = run(edit(pick("LoopGap"),flags=ALL^1024))
assert partial[0]["coverage"] != ALL and "eye2_queue_ms" not in partial[0]
unknown = run([x for x in rows if x.kind!="ResourceBuild"])[0]
assert "eye1_pending_build_ms" not in unknown and unknown["eye1_pending_n"]==2
with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
    path = Path(d)/"report.csv"
    loop_report({"test":rows},hz,path)
    with path.open(newline="") as f:
        assert len(list(csv.DictReader(f)))==64
    try:
        loop_report({"test":rows},hz,path)
        assert False
    except FileExistsError:
        pass
print("PASS dropped records, duplicates, scope, capture, stale generation, absent build, coverage, clock, CSV and no overwrite")
