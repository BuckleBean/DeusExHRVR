"""Read a completed SlowFrameLog recording. Python 3.10+, standard library.
python -B SlowFrameReport.py FILE.bin [--csv NEW.csv]
Times are elapsed ms unless noted. Nested stages must not be added.
"""
import argparse
import csv
import struct
from collections import Counter, defaultdict, namedtuple
from math import ceil
from pathlib import Path
from statistics import mean, median

HEADER = struct.Struct("<4IQ4I2Q2I")
ROW = struct.Struct("<4I10Q")
Record = namedtuple("Record", "serial kind thread flags frame sequence start end cycles0 cycles1 cpu0 cpu1 a b")
NAMES = ("_ Camera Original CameraLock Actor Skeleton PoseLock Hand Body SceneCreate "
         "SceneDraw Offer Acquire Copy Flush Release Event Mirror Desktop Uploads GpuScene "
         "GpuCopy GpuMissing Trigger Seal Begin Stop CameraTail SceneLock GpuReady BodyBuffer PlayerEntry").split()
MISSING = "_ unsupported pending disjoint invalid overflow noScene scopeProbe wrongThread".split()


def read(path):
    data = Path(path).read_bytes()
    if len(data) < HEADER.size:
        raise ValueError("Incomplete recording")
    magic, version, pid, size, hz, capacity, good, drops, active, first, last, saved, _ = HEADER.unpack_from(data)
    if (magic, version, size, capacity, good) != (0x31465253, 1, ROW.size, 12288, 4096):
        raise ValueError("Unrecognized SlowFrameLog format")
    if not hz or active >= 3 or saved > 2 or len(data) != HEADER.size + size*(3*capacity+good):
        raise ValueError("Incomplete or invalid recording")
    banks = {}
    seen = set()
    for index in range(4):
        name = "comparison" if index == 3 else ("rolling" if index == active else "saved")+str(index)
        offset = HEADER.size+index*size*capacity
        rows = []
        for i in range(good if index == 3 else capacity):
            r = Record(*ROW.unpack_from(data, offset+i*size))
            if not r.serial:
                continue
            if r.serial in seen or not 0 < r.kind < len(NAMES) or r.end < r.start or not r.thread:
                raise ValueError("Invalid row, read again after exit")
            seen.add(r.serial)
            rows.append(r._replace(kind=NAMES[r.kind]))
        if rows:
            banks[name] = sorted(rows, key=lambda r: r.serial)
    return dict(pid=pid, hz=hz, drops=drops, saved=saved, first=first, last=last), banks


def intervals(rows, stage, hz):
    """Only adjacent, linked events on the same thread. CPU clock units are 100 ns."""
    prev = None
    for r in rows:
        if r.kind in ("Begin", "Stop"):
            prev = None
        if r.kind != stage:
            continue
        valid = (r.flags & 1) if stage == "Camera" else ((r.flags & 0x1ffff) == 259)
        if not r.sequence or not valid:
            prev = None
            continue
        if (prev and prev.thread == r.thread and prev.sequence+1 == r.sequence and
                (stage != "Offer" or prev.frame+1 == r.frame) and 0 < r.start-prev.start <= hz/10):
            yield prev, r
        prev = r


def describe(name, rows, hz):
    print(f"\n{name}, {len(rows)} records")
    # Spans before the trigger provide the local comparison. Split at the
    # beginning of the qualifying 24 intervals, not at detection time.
    trigger = next((r for r in reversed(rows) if r.kind == "Trigger"), None)
    if trigger:
        onset = trigger.start-trigger.a
        print(f"  Trigger at frame {trigger.frame}, qualifying mean {trigger.a*1000/(hz*24):.2f} ms")
        earlier = [r for r in rows if onset-2*hz <= r.start < onset and r.serial < trigger.serial]
        if earlier:
            describe("preceding timing", [r for r in earlier if r.kind not in ("Trigger","Seal")], hz)
        rows = [r for r in rows if onset-hz//1000 <= r.start <= trigger.end+2*hz]
        print(f"\n{name} near slowdown, {len(rows)} records")
    for stage in ("Camera", "Offer"):
        pairs = list(intervals(rows, stage, hz))
        if not pairs:
            continue
        wall = [(y.start-x.start)*1000/hz for x, y in pairs]
        print(f"  {stage} spacing, {len(wall)} intervals, mean {mean(wall):.3f} ms")
        for tid in sorted({x.thread for x, _ in pairs}):
            valid = [(x, y) for x, y in pairs if x.thread == tid and 0 < x.cycles0 <= y.cycles0
                     and 0 < x.cpu0 <= y.cpu0]
            if not valid:
                continue
            elapsed = sum(y.start-x.start for x, y in valid)*1000/hz
            cpu = sum(y.cpu0-x.cpu0 for x, y in valid)/10000
            cycles = mean(y.cycles0-x.cycles0 for x, y in valid)/1e6
            print(f"    thread {tid}, {elapsed:.1f} ms wall, {cpu:.1f} ms coarse CPU, "
                  f"{cycles:.2f} million cycles/interval")
    spans = defaultdict(list)
    ready, missing, results = Counter(), Counter(), Counter()
    for r in rows:
        if r.kind in ("Trigger", "Seal"):
            print(f"  {r.kind} near frame {r.frame}, 24-interval mean {r.a*1000/(hz*24):.2f} ms")
        elif r.kind == "GpuReady":
            ready[r.flags] += 1
        elif r.kind == "GpuMissing":
            missing[MISSING[r.flags] if r.flags < len(MISSING) else "unknown"] += 1
        elif r.kind in ("GpuScene", "GpuCopy"):
            if r.b and r.sequence and (r.kind == "GpuCopy" or r.flags & 3 == 3):
                spans[r.kind].append(r.a*1000/r.b)
        elif r.kind == "Uploads":
            spans["UploadTotal"].append(r.a*1000/hz)
            spans["LongestUpload"].append(r.b*1000/hz)
        elif r.kind not in ("Begin", "Stop"):
            spans[r.kind].append((r.end-r.start)*1000/hz)
            if r.kind == "Desktop":
                results[hex(r.flags)] += 1
    print(f"  Previous GPU copy query status {dict(ready)} (0 ready, 1 pending)")
    print(f"  Missing GPU {dict(missing)}, desktop results {dict(results)}")
    print("  Stage              Count    Mean   Median     P95     Max  (ms)")
    for k, v in spans.items():
        print(f"  {k:18} {len(v):5} {mean(v):7.3f} {median(v):8.3f} "
              f"{sorted(v)[ceil(.95*len(v))-1]:7.3f} {max(v):7.3f}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("file", type=Path)
    p.add_argument("--csv", type=Path)
    args = p.parse_args()
    meta, banks = read(args.file)
    print(meta)
    print("Banks can overlap. The rolling bank may include earlier retained rows.")
    for name, rows in banks.items():
        describe(name, rows, meta["hz"])
    if args.csv:
        with args.csv.open("x", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["bank", "qpc_hz", *Record._fields])
            for name, rows in banks.items():
                writer.writerows((name, meta["hz"], *r) for r in rows)


if __name__ == "__main__":
    main()
