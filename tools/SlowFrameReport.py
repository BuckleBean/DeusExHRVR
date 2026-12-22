"""Read a completed SlowFrameLog recording. Python 3.10+, standard library.
python -B SlowFrameReport.py FILE.bin [--csv NEW.csv] [--draw-csv NEW-DRAWS.csv]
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
         "GpuCopy GpuMissing Trigger Seal Begin Stop CameraTail SceneLock GpuReady BodyBuffer PlayerEntry "
         "DrawWork DrawTime BufferWork BufferGroup DrawSummary GpuEye DrawPaths "
         "PrepCounts PrepModel PrepUpload PrepSummary ScenePhase SceneGap "
         "LoopPhase LoopGap ResourceCost ResourceEye ResourceBuild EyeStage EyeBatch EyeSummary "
         "PassRun PassSummary").split()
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


DETAIL = ("DrawWork", "DrawTime", "BufferWork", "BufferGroup", "DrawSummary", "DrawPaths")
ORIGINS = ("model", "terrain", "other_native")
PASSES = ("depth_write", "known_light", "equal_read", "other_state")
SIZES = ("small", "large")
PATHS = tuple(f"{src}_{stage}_{sz}" for src in ORIGINS for stage in PASSES for sz in SIZES)
EXTENDED = ("selector_misses", "model_states", "terrain_states", *PATHS, "unpaired_small", "unpaired_large")
SLOTS = ("world", "scene", "drawable", "skin", "instance", "extra", "tessellation")
WIDTHS = (192, 912, 64, 2688, 128, 112, 16)
GROUPS = ("other", "eye1", "eye2", "scope")


def unpack_pair(value):
    return value & 0xffffffff, value >> 32


PREP = ("PrepCounts", "PrepModel", "PrepUpload", "PrepSummary")
UPLOADS = ("first256", "later", "mixed", "other")
BUCKETS = ("under300ns", "300to600ns", "600to1000ns", "1to2us", "2to5us", "over5us")


def prep_frames(rows):
    """Emit only complete matched first-view pairs. All times are raw sampled ticks."""
    pending = defaultdict(list)
    for r in rows:
        if r.kind in PREP:
            pending[r.thread, r.frame, r.sequence, r.start].append(r)
    for (thread, frame, seq, _), items in pending.items():
        index = {(r.kind, r.flags): r for r in items}
        summaries = [r for r in items if r.kind == "PrepSummary"]
        if not seq or len(summaries) != 1 or len(index) != len(items) or frame % 4 != 1:
            continue
        h = summaries[0]
        buffers = bool(h.flags & 1)
        if h.flags & ~15 or buffers != bool(frame & 4) or h.cycles0 != frame//8 % (17 if buffers else 31):
            continue
        if len(items) != (11 if buffers else 7):
            continue
        pair = []
        try:
            for eye in (1, 2):
                c = index["PrepCounts", eye]
                out = dict(thread=thread, frame=frame, sequence=seq, eye=eye, buffers=int(buffers),
                           filter=int(bool(h.flags & 2)), scope=int(bool(h.flags & 4)),
                           capture=int(bool(h.flags & 8)), phase=h.cycles0, models=c.cycles0,
                           early=c.cycles1, fallback=c.cpu0, states=c.cpu1, calls=c.a, eligible=c.b)
                if out["early"]+out["fallback"] > out["models"] or c.b > c.cycles0:
                    break
                if buffers:
                    count = 0
                    for j, key in enumerate(UPLOADS):
                        row = index["PrepUpload", eye | (j << 2)]
                        n, samples = unpack_pair(row.cycles0)
                        bins = unpack_pair(row.cpu1)+unpack_pair(row.a)+unpack_pair(row.b)
                        if (samples != sum(bins) or samples != (n+16-(-h.cycles0 % 17))//17
                                or row.cpu0 > row.cycles1 or not samples and row.cycles1):
                            raise ValueError
                        count += n
                        out.update({key+"_"+k: v for k, v in zip(
                            ("count", "samples", "ticks", "peak")+BUCKETS,
                            (n, samples, row.cycles1, row.cpu0)+bins)})
                    if count != c.a or out["first256_count"] != min(256, count-out["mixed_count"]-out["other_count"]):
                        break
                else:
                    v, m = index["PrepModel", eye], index["PrepModel", eye | 4]
                    if (v.cycles0 > min(c.b, out["early"]+out["fallback"]) or
                            v.a+m.cycles0 > v.cycles0 or m.a or m.b):
                        break
                    out.update(timed=v.cycles0, before_state=v.cycles1, state=v.cpu0, after_state=v.cpu1,
                               direct_gaps=v.a, direct_ticks=v.b, matrix_gaps=m.cycles0,
                               before_matrix=m.cycles1, matrix=m.cpu0, after_matrix=m.cpu1)
                pair.append(out)
        except (KeyError, ValueError):
            continue
        if len(pair) == 2:
            yield from pair


def describe_prep(rows, hz):
    pairs = list(prep_frames(rows))
    if not pairs:
        return
    print("  First scene per eye. Raw sampled means in ns, no extrapolation or timer subtraction.")
    for enabled in sorted({v["filter"] for v in pairs}):
        for eye in (1, 2):
            a = [v for v in pairs if v["eye"] == eye and v["filter"] == enabled
                 and not v["scope"] and not v["capture"]]
            if not a:
                continue
            def total(key):
                return sum(x.get(key, 0) for x in a)
            print(f"  Eye {eye}, filter {enabled}, {len(a)} frames, {total('models')} models,"
                  f" {total('early')} early, {total('fallback')} full-check forwards")
            for key, stages in (("timed", ("before_state", "state", "after_state")),
                                ("matrix_gaps", ("before_matrix", "matrix", "after_matrix")),
                                ("direct_gaps", ("direct_ticks",))):
                n = total(key)
                if n:
                    print(f"    {n} {key}", *(f"{k}={1e9*total(k)/hz/n:.1f}" for k in stages))
            for key in UPLOADS:
                n = total(key+"_samples")
                if n:
                    print(f"    {key} {n}/{total(key+'_count')},"
                          f" mean {1e9*total(key+'_ticks')/hz/n:.1f} ns,"
                          f" >=2 us {total(key+'_2to5us')+total(key+'_over5us')}")


def export_prep(path, banks, hz):
    data = [dict(bank=name, qpc_hz=hz, **v) for name, rows in banks.items() for v in prep_frames(rows)]
    with path.open("x", newline="") as f:
        writer = csv.DictWriter(f, list(dict.fromkeys(k for v in data for k in v)))
        writer.writeheader()
        writer.writerows(data)


def detail_frames(rows, hz):
    """Only join complete same-offer rows. Mixed calls remain an independent group."""
    pending = defaultdict(list)
    for r in rows:
        if r.kind in DETAIL:
            pending[r.thread, r.frame, r.sequence, r.start].append(r)
    for (thread, frame, seq, _), items in pending.items():
        index = {(r.kind, r.flags): r for r in items}
        summaries = [r for r in items if r.kind == "DrawSummary"]
        if len(summaries) != 1 or len(items) != len(index):
            continue
        header = summaries[0]
        if header.flags & ~13 or not 0 < header.a < 16 or header.b >= 512:
            continue
        buckets = [i for i in range(4) if header.a & (1 << i)]
        singles = [i for i in range(9) if header.b & (1 << i)]
        expected = {(kind, i) for i in buckets for kind in DETAIL[:3]}
        if header.flags & 8:
            expected.update(("DrawPaths", i) for i in buckets if ("DrawWork", i) in index
                            and unpack_pair(index["DrawWork", i].cpu0)[0])
        expected.update(("BufferGroup", i) for i in singles)
        expected.add(("DrawSummary", header.flags))
        if set(index) != expected:
            continue
        groups, costs = {}, {}
        for i in buckets:
            w, t, b = (index[kind, i] for kind in DETAIL[:3])
            models, two = unpack_pair(w.cycles0)
            states, sent = unpack_pair(w.cycles1)
            draws, small = unpack_pair(w.cpu0)
            resources, samplers = unpack_pair(w.cpu1)
            hands, bodies = unpack_pair(w.a)
            nmodels, nstates = unpack_pair(t.a)
            mixed, pending_slots = unpack_pair(b.a)
            slots = [n for packed in (b.cycles0, b.cycles1, b.cpu0, b.cpu1) for n in unpack_pair(packed)]
            calls = slots.pop()
            if (t.cpu0 > t.cycles1 or nstates > states or nmodels > models or t.b > draws
                    or small > draws or two > models or mixed > calls or hands+bodies > sent):
                break
            g = dict(models=models, two_sided=two, forwarded=sent, hands=hands, bodies=bodies,
                     states=states, resources=resources, samplers=samplers, indexed=draws,
                     small=small, indices=w.b, calls=calls, mixed=mixed, pending=pending_slots,
                     flush_ticks=b.b, select_ticks=t.cycles0, state_ticks=t.cycles1, native_ticks=t.cpu0,
                     indexed_ticks=t.cpu1, select_samples=nmodels, state_samples=nstates, indexed_samples=t.b)
            if header.flags & 8:
                misses, sites = unpack_pair(header[8+i])
                model, terrain = sites & 65535, sites >> 16
                if misses > models or model+terrain > states or (draws and not header.flags & 1):
                    break
                g.update(selector_misses=misses, model_states=model, terrain_states=terrain)
                if header.flags & 1:
                    payload = index["DrawPaths", i][8:] if draws else (0,)*6
                    values = [(v >> shift) & 65535 for v in payload for shift in (0,16,32,48)]
                    lost_small = small-sum(values[::2])
                    lost_large = draws-small-sum(values[1::2])
                    if (min(lost_small, lost_large)<0 or sum(values[:8])>model or sum(values[8:16])>terrain
                            or sum(values[16:])>states-model-terrain):
                        break
                    g.update(zip(PATHS, values))
                    g.update(unpaired_small=lost_small, unpaired_large=lost_large)
            for name, width, count in zip(SLOTS, WIDTHS, slots):
                g[name] = count
                g[name+"_bytes"] = count*width
            groups[GROUPS[i]] = g
        if len(groups) != len(buckets):
            continue
        for i in singles:
            r = index["BufferGroup", i]
            costs[i] = (r.a, r.b)
        if (sum(g["calls"] for g in groups.values()) != sum(n for n, _ in costs.values())
                or sum(g["flush_ticks"] for g in groups.values()) != sum(t for _, t in costs.values())):
            continue
        yield dict(thread=thread, frame=frame, sequence=seq, observer=bool(header.flags & 1),
                   capture=bool(header.flags & 4), groups=groups, costs=costs, hz=hz)


def describe_detail(rows, hz):
    if not any(r.kind in DETAIL for r in rows):
        return
    frames = list(detail_frames(rows, hz))
    print(f"  Complete detailed frames {len(frames)} of {sum(r.kind=='DrawSummary' for r in rows)} summaries")
    offers = Counter((r.thread, r.frame, r.sequence) for r in rows
                     if r.kind == "Offer" and r.flags == 259 and r.sequence)
    valid = [f for f in frames if not f["capture"] and
             offers[f["thread"], f["frame"], f["sequence"]] == 1 and
             "eye1" in f["groups"] and "eye2" in f["groups"]]
    trigger = next((r for r in reversed(rows) if r.kind == "Trigger"), None)
    windows = [("stereo", valid)]
    if trigger:
        windows.append(("first 72 from onset", [f for f in valid if trigger.sequence-24 <= f["sequence"] < trigger.sequence+48]))
    for label, window in windows:
        if not window:
            continue
        observed = sum(f["observer"] for f in window)
        print(f"  {label} excluding interface shots, {len(window)} samples, DrawIndexed available {observed}")
        for group in GROUPS:
            work = [f["groups"][group] for f in window if group in f["groups"]]
            if not work:
                continue
            total = sum((Counter(g) for g in work), Counter())
            print(f"    {group} ({len(work)} active) mean per active sample " +
                  " ".join(f"{k}={total[k]/len(work):.1f}" for k in
                  ("models", "two_sided", "forwarded", "hands", "bodies", "states", "resources", "samplers", "calls", "mixed", "pending")))
            print("      completed slots (mean writes / bytes) " +
                  " ".join(f"{k}={total[k]/len(work):.1f}/{total[k+'_bytes']/len(work):.0f}" for k in SLOTS))
            active_draws = [f["groups"][group] for f in window if f["observer"] and group in f["groups"]]
            if active_draws:
                print("      observed indexed " + " ".join(f"{k}={mean(g[k] for g in active_draws):.1f}" for k in ("indexed","small","indices")))
            extra = [g for g in work if "selector_misses" in g]
            if extra:
                print("      " + " ".join(f"{k}={mean(g[k] for g in extra):.1f}" for k in EXTENDED[:3]))
            paths = [g for g in active_draws if "unpaired_small" in g]
            if paths:
                def sizes(prefix):
                    return "/".join(f"{mean(g[prefix+'_'+size] for g in paths):.1f}" for size in SIZES)
                print(f"      small/large per sample by engine state, unpaired={sizes('unpaired')}")
                for src in ORIGINS:
                    print("        " + src + " " + " ".join(f"{s}={sizes(src+'_'+s)}" for s in PASSES))
            stages = (("selection","select","select"),("native state excl. buffers","native","state"),
                      ("remaining state hook","extra","state"),("DrawIndexed","indexed","indexed"))
            for name, ticks, sample in stages:
                n = total[sample+"_samples"]
                if not n:
                    continue
                duration = total["state_ticks"]-total["native_ticks"] if ticks == "extra" else total[ticks+"_ticks"]
                print(f"      {name} {duration*1e9/(n*hz):.0f} ns/call over {n} timed samples")
        for i, name in enumerate(SLOTS+("mixed","empty")):
            count = sum(f["costs"].get(i,(0,0))[0] for f in window)
            ticks = sum(f["costs"].get(i,(0,0))[1] for f in window)
            if count:
                print(f"    Buffer loop {name} only {ticks*1000/(hz*len(window)):.4f} ms/frame over {count} calls")


def export_detail(path, banks, hz):
    with path.open("x", newline="") as stream:
        writer = None
        for bank, rows in banks.items():
            for f in detail_frames(rows, hz):
                for group, g in f["groups"].items():
                    row = dict(bank=bank, qpc_hz=hz, thread=f["thread"], frame=f["frame"],
                               sequence=f["sequence"], indexed_available=f["observer"],
                               interface_shot=f["capture"], group=group, **g)
                    for key in EXTENDED:
                        row.setdefault(key, "")
                    # Frame totals appear only once, alongside the first group.
                    first = group == next(iter(f["groups"]))
                    for i, name in enumerate(SLOTS+("mixed", "empty")):
                        n, ticks = f["costs"].get(i, (0,0))
                        row["frame_"+name+"_calls"] = n if first else ""
                        row["frame_"+name+"_ticks"] = ticks if first else ""
                    if writer is None:
                        writer = csv.DictWriter(stream, fieldnames=list(row))
                        writer.writeheader()
                    writer.writerow(row)


SCENE = ("unassigned", "effects", "interface", "cloth_join", "cloth_apply",
         "cleanup", "scene_update", "frame_to_match")
METRICS = ("total", "join", "work", "wait")
SCENE_MASK = 0x7fe  # seven stage hooks and three job hooks


def scene_frames(rows, hz):
    """Decode complete camera-thread windows. Metrics inside a stage are inclusive."""
    # Extra lens replays can occur even with an ordinary camera flag.
    views = defaultdict(Counter)
    for r in rows:
        if r.kind == "SceneLock":
            views[r.sequence]["locks"] += 1
            views[r.sequence]["lens"] += int(bool(r.flags & 1))
        elif r.kind == "SceneDraw":
            views[r.sequence]["draws"] += 1
            views[r.sequence][r.flags & 3] += 1
        elif r.kind == "Offer":
            views[r.sequence]["offers"] += 1
            views[r.sequence]["pair"] += int(r.flags == 259)
    pending = defaultdict(list)
    cameras, creates = {}, {}
    for r in rows:
        key = r.thread, r.sequence
        if r.kind in ("Begin", "Stop"):
            pending.clear()
            cameras.clear()
            creates.clear()
        elif r.kind == "Camera":
            cameras[key] = r
        elif r.kind == "SceneCreate":
            creates.setdefault(key, r)
        elif r.kind == "ScenePhase":
            pending[key].append(r)
        elif r.kind == "SceneGap":
            group = pending.pop(key, [])
            cam, create = cameras.pop(key, None), creates.pop(key, None)
            if (not cam or not create or not r.sequence or cam.flags != 1 or cam.frame != r.frame
                    or not cam.end <= r.start <= r.end <= create.start
                    or r.flags & ~0xffe or r.cycles1 < r.cycles0 or len(group) != r.b):
                continue
            values = {}
            for part in group:
                stage, metric, count = part.flags & 255, (part.flags >> 8) & 255, part.flags >> 16
                if (not count or stage >= len(SCENE) or metric >= len(METRICS)
                        or (stage, metric) in values or part.frame != r.frame
                        or part.start != r.end or part.end != r.end):
                    break
                values[stage, metric] = (count, part.a, part.b)
            if len(values) != r.b or (0, 0) not in values:
                continue
            ticks = r.end - r.start
            cycles = r.cycles1 - r.cycles0
            totals = [v for (_, m), v in values.items() if not m]
            if sum(v[1] for v in totals) != ticks or sum(v[2] for v in totals) != cycles:
                continue
            if any((s, int(m > 1)) not in values or
                   v[1] > values[s, int(m > 1)][1] or v[2] > values[s, int(m > 1)][2]
                   for (s, m), v in values.items() if m):
                continue
            v = views[r.sequence]
            ordinary = (v["pair"] == v["offers"] == 1 and not v["lens"] and
                        v["locks"] == v["draws"] == v[1]+v[2] and v[1] == v[2] > 0)
            item = dict(sequence=r.sequence, camera=r.frame, thread=r.thread, qpc=r.start, hz=hz,
                        ordinary=int(ordinary), lens_calls=v["lens"],
                        coverage=r.flags & SCENE_MASK, nested_wait=int(bool(r.flags & 0x800)),
                        unmatched=r.a, gap_ms=ticks*1000/hz, gap_cycles=cycles,
                        outside_ms=(create.start-cam.end-ticks)*1000/hz)
            for i, label in enumerate(SCENE):
                for j, suffix in enumerate(METRICS):
                    prefix = label if not j else label+"_"+suffix
                    seen = (not i or r.flags & (1 << i)) and (not j or r.flags & (1 << (7+j)))
                    n, t, c = values.get((i, j), (0, 0, 0))
                    item[prefix+"_n"] = n if seen else None
                    item[prefix+"_ms"] = t*1000/hz if seen else None
                    item[prefix+"_cycles"] = c if seen else None
            yield item


def describe_scene(rows, hz):
    count = sum(r.kind == "SceneGap" for r in rows)
    if not count:
        return
    decoded = list(scene_frames(rows, hz))
    covered = [r for r in decoded if r["coverage"] == SCENE_MASK]
    complete = [r for r in covered if r["ordinary"]]
    print(f"  Camera to scene: {len(complete)} ordinary, {len(covered)-len(complete)} other or unpaired, "
          f"{len(decoded)-len(covered)} partial "
          f"coverage, {count-len(decoded)} rejected. Coverage masks "
          f"{dict(Counter(hex(r['coverage']) for r in decoded))}")
    if not complete:
        return
    trigger = next((r for r in reversed(rows) if r.kind == "Trigger"), None)
    groups = [("recorded", complete)]
    if trigger:
        onset = trigger.start-trigger.a
        groups = [("preceding", [x for x in complete if onset-2*hz <= x["qpc"] < onset]),
                  ("slow window", [x for x in complete if onset <= x["qpc"] <= trigger.end+2*hz])]
    for label, sample in groups:
        if not sample:
            continue
        def avg(k):
            return mean(x[k] for x in sample)
        print(f"  {label}: {len(sample)} windows, mean {avg('gap_ms'):.3f} ms, "
              f"{avg('gap_cycles')/1e6:.2f} M cycles, {avg('outside_ms'):.3f} ms outside timers, "
              f"{sum(x['unmatched'] for x in sample)} unmatched creates")
        print("    Stage              Used    Mean ms   M cycles    Join ms    Work ms    Wait ms   Wait calls")
        for stage in SCENE:
            used = sum(x[stage+"_n"] > 0 for x in sample)
            print(f"    {stage:17} {used:5} {avg(stage+'_ms'):10.4f} {avg(stage+'_cycles')/1e6:10.3f}"
                  f" {avg(stage+'_join_ms'):10.4f} {avg(stage+'_work_ms'):10.4f}"
                  f" {avg(stage+'_wait_ms'):10.4f} {sum(x[stage+'_wait_n'] for x in sample):12}")
        print("    Stage means include skipped calls as zero. Job columns are included in the stage.")
        print(f"    Wait includes immediate returns. Windows with waits inside helped jobs: "
              f"{sum(x['nested_wait'] for x in sample)}. Do not add nested columns.")


def export_scene(path, banks, hz):
    with path.open("x", newline="") as f:
        writer = None
        for bank, rows in banks.items():
            for item in scene_frames(rows, hz):
                if writer is None:
                    writer = csv.DictWriter(f, fieldnames=["bank", *item])
                    writer.writeheader()
                writer.writerow(dict(bank=bank, **item))


def describe(name, rows, hz):
    print(f"\n{name}, {len(rows)} records")
    # Spans before the trigger provide the local comparison. Split at the
    # beginning of the qualifying 24 intervals, not at detection time.
    trigger = next((r for r in reversed(rows) if r.kind == "Trigger"), None)
    if trigger:
        spike = trigger.flags & 256
        onset = trigger.start-(trigger.a//24 if spike else trigger.a)
        label = "main eye draw" if trigger.flags & 512 else "single camera interval" if spike else "qualifying mean"
        print(f"  Trigger at frame {trigger.frame}, {label} {trigger.a*1000/(hz*24):.2f} ms")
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
            suffix = " (early seal to preserve onset)" if r.kind == "Seal" and r.b else ""
            label = "single camera interval" if r.flags & 256 else "24-interval mean"
            print(f"  {r.kind} near frame {r.frame}, {label} {r.a*1000/(hz*24):.2f} ms{suffix}")
        elif r.kind == "GpuReady":
            ready[r.flags] += 1
        elif r.kind == "GpuMissing":
            missing[MISSING[r.flags] if r.flags < len(MISSING) else "unknown"] += 1
        elif r.kind in DETAIL or r.kind in PREP or r.kind in ("ScenePhase", "SceneGap",
                "LoopPhase", "LoopGap", "ResourceCost", "ResourceEye", "ResourceBuild",
                "PassRun", "PassSummary", "EyeStage", "EyeBatch", "EyeSummary"):
            continue
        elif r.kind == "GpuEye":
            if r.b and r.sequence and r.flags in (1, 2):
                spans[f"GpuFirstEye{r.flags}"].append(r.a*1000/r.b)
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
    p.add_argument("--draw-csv", type=Path, help="new decoded per-eye detail file")
    p.add_argument("--prep-csv", type=Path, help="new file of matched first-view RenderPrepLog samples")
    p.add_argument("--scene-csv", type=Path, help="camera-to-scene breakdown from RenderPrepLog=2")
    p.add_argument("--loop-csv", type=Path, help="game loop and per-eye resources from RenderPrepLog=3")
    p.add_argument("--eye-csv", type=Path, help="paired main draws and grouped rendering from RenderPrepLog=4")
    p.add_argument("--pass-csv", type=Path, help="matched native pass timings and controls from RenderPrepLog=5")
    args = p.parse_args()
    meta, banks = read(args.file)
    print(meta)
    print("Banks can overlap. The rolling bank may include earlier retained rows.")
    from LoopTimingReport import loop_report
    loop_report(banks, meta["hz"], args.loop_csv)
    from EyeStageReport import eye_report
    eye_report(banks, meta["hz"], args.eye_csv)
    from WorldPassReport import pass_report
    pass_report(banks, meta["hz"], args.pass_csv)
    for name, rows in banks.items():
        describe(name, rows, meta["hz"])
        describe_detail(rows, meta["hz"])
        describe_prep(rows, meta["hz"])
        describe_scene(rows, meta["hz"])
    if args.scene_csv:
        export_scene(args.scene_csv, banks, meta["hz"])
    if args.prep_csv:
        export_prep(args.prep_csv, banks, meta["hz"])
    if args.draw_csv:
        export_detail(args.draw_csv, banks, meta["hz"])
    if args.csv:
        with args.csv.open("x", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["bank", "qpc_hz", *Record._fields])
            for name, rows in banks.items():
                writer.writerows((name, meta["hz"], *r) for r in rows)


if __name__ == "__main__":
    main()
