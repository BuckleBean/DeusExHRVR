"""Run with the isolated EyeStageChecks recording. No game or headset."""
import csv
import contextlib
import io
import sys
import tempfile
from pathlib import Path
from SlowFrameReport import read
from EyeStageReport import STAGES, eye_frames, eye_report

meta, banks = read(sys.argv[1])
rows = banks["rolling0"]
hz = meta["hz"]


def decode(data):
    return list(eye_frames(data, hz))


pairs = decode(rows)
assert len(pairs) == 64 and sum(x["detail"] for x in pairs) == 48
assert {x["eye1_phase"] for x in pairs} == set(range(33))
for x in pairs:
    assert x["equal_counts"] and x["eye1_phase"] == x["eye2_phase"]
    for eye in (1, 2):
        k = f"eye{eye}_"
        assert x[k+"batches"] == 4 and x[k+"last_states"] == 5
        assert x[k+"first_states"] == 128 and x[k+"peak_at"] in range(4)
        assert x[k+"model_material_n"] == x[k+"model_prep_n"] == x[k+"model_submit_n"] == 261
        assert x[k+"terrain_material_n"] == x[k+"terrain_prep_n"] == x[k+"terrain_submit_n"] == 128
        assert x[k+"indexed_n"] == x[k+"uploads_n"] == 389 and x[k+"short_n"] == 301
        assert x[k+"indices"] == sum(range(389))
        assert x[k+"grouped_ms"] <= x[k+"ms"] and x[k+"grouped_cycles"] <= x[k+"cycles"]
        for stage in STAGES:
            assert bool(x[k+stage+"_samples"]) == (k+stage+"_us" in x) == bool(x["detail"])


def pick(kind, q=1):
    return next(r for r in rows if r.kind == kind and r.sequence == q)


def reject(old, *changes):
    changed = [x for x in rows if x != old]
    changed.extend(changes)
    data = decode(sorted(changed, key=lambda x: x.serial))
    assert len(data) == 63 and all(x["sequence"] != old.sequence for x in data)


h, b, t = map(pick, ("EyeSummary", "EyeBatch", "EyeStage"))
for r in (h, b, t):
    reject(r)
    reject(r, r, r)
    for field in ("thread", "frame", "start", "end", "b", "flags"):
        reject(r, r._replace(**{field: getattr(r, field)+1}))
for field, val in (("cycles0", 31), ("cycles0", 127), ("cpu0", 8), ("cpu1", 17), ("a", 2)):
    reject(h, h._replace(**{field: val}))
reject(b, b._replace(cpu0=b.cpu0+1))
reject(b, b._replace(cycles1=2**62))
reject(t, t._replace(cycles1=t.cycles0+1))
reject(t, t._replace(cpu1=t.cpu0+1))
control = pick("EyeStage", 4)
reject(control, control._replace(cycles1=1))
for kind, flag in (("SceneLock", 1), ("Offer", 3), ("LoopGap", 8190)):
    old = pick(kind)
    reject(old, old._replace(flags=flag))
assert not decode([x for x in rows if x.kind != "EyeSummary"])
with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
    path = Path(d)/"eyes.csv"
    eye_report({"test": rows}, hz, path)
    with path.open(newline="") as f:
        data = list(csv.DictReader(f))
    assert len(data) == 64 and data[3]["eye1_indexed_us"] == "" and data[3]["eye2_indexed_n"] == "389"
    try:
        eye_report({"test": rows}, hz, path)
        assert False
    except FileExistsError:
        pass
print("PASS 64 matched pairs, 48 sampled, 16 controls, 32 phases, all stage and group totals, CSV and no overwrite")
print("PASS missing/duplicate, mask, stale, capture, bad clock, batch, stage, generation, scope and control rejection")
