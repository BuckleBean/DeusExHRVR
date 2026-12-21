"""Paired rendering in RenderPrepLog=4. Python 3.10+. No extrapolation of sparse samples."""
import csv
from collections import Counter, defaultdict
from statistics import median
from LoopTimingReport import ALL, loop_frames, need, only

STAGES = ("model_prep", "terrain_prep", "model_material", "terrain_material", "model_submit",
          "terrain_submit", "state_hook", "native_state", "uploads", "indexed")
GROUPS = ("models", "terrain", "mixed", "first", "peak", "last")
COUNTS = ("states", "models", "terrain", "uploads", "indexed", "short")
WORK = ("model_submit_n", "terrain_submit_n", "state_hook_n", "uploads_n", "indexed_n", "short_n", "indices")


def unpack(n):
    return n & 0xffffffff, n >> 32


def decode_eye(g, eye, render, hz):
    draw = next(x for x in g["SceneDraw"] if x.flags & 3 == eye)
    head = only([x for x in g["EyeSummary"] if x.flags & 3 == eye])
    detail = bool(render & 3)
    phase = ((render >> 2)*3 + (render & 3)) & 31 if detail else 32
    need(head.flags == (eye | (4 if detail else 0)) and head.cpu1 == phase)
    need(head.b == only(g["LoopGap"]).b and head.cycles0 == 63)
    need(head.thread == draw.thread and head.frame == draw.frame == render)
    need(head.start == draw.start and head.start <= head.end <= draw.end and draw.serial < head.serial)
    duration = head.end-head.start
    n, peak = head.cycles1, head.cpu0
    need(0 <= peak < n and head.a == len(STAGES)+len(GROUPS))
    result = dict(batches=n, peak_at=peak, phase=phase, draw_ms=1000*duration/hz)

    def events(kind, names):
        rows = [x for x in g[kind] if x.flags & 3 == eye]
        need(len(rows) == len(names))
        for i, x in enumerate(rows):
            need(x.flags >> 2 == i and x.b == head.b and x.frame == render and x.thread == head.thread)
            need(x.start == head.start and x.end == head.end and draw.serial < x.serial < head.serial)
            yield names[i], x

    elapsed = 0
    for name, x in events("EyeStage", STAGES):
        calls, samples, ticks, longest = x.cycles0, x.cycles1, x.cpu0, x.cpu1
        need(samples <= calls and longest <= ticks and ticks <= samples*longest)
        need(detail or not samples)
        need(name == "indexed" or not x.a)
        result[name+"_n"] = calls
        result[name+"_samples"] = samples
        if name == "indexed":
            result["indices"] = x.a
        if samples:
            result[name+"_us"] = 1e6*ticks/hz/samples
            result[name+"_max_us"] = 1e6*longest/hz
        elapsed += ticks
    need(elapsed <= duration)
    for what in ("model", "terrain"):
        need(result[what+"_material_n"] <= min(result[what+"_prep_n"], result[what+"_submit_n"]))
    groups = {}
    for name, x in events("EyeBatch", GROUPS):
        values = (*unpack(x.cpu0), *unpack(x.cpu1), *unpack(x.a))
        need(values[5] <= values[4] and x.cycles0 <= duration and x.cycles1 <= draw.cycles1-draw.cycles0)
        groups[name] = (x.cycles0, x.cycles1, *values)
        result[name+"_ms"] = 1000*x.cycles0/hz
        result[name+"_cycles"] = x.cycles1
        result.update({name+"_"+label: v for label, v in zip(COUNTS, values)})
    # Only the mix groups tile the interval. The location rows overlap them.
    total = [sum(groups[k][i] for k in GROUPS[:3]) for i in range(8)]
    ticks, cycles, states, models, terrain, uploads, indexed, short = total
    need(ticks <= duration and cycles <= draw.cycles1-draw.cycles0)
    need([states, models, terrain, uploads, indexed] ==
         [result[k+"_n"] for k in ("state_hook", "model_submit", "terrain_submit", "uploads", "indexed")])
    need(n == max(1, (states+127)//128))
    need(result["last_states"] == states-128*(n-1) and result["first_states"] == min(128, states))
    need(result["peak_states"] == (result["last_states"] if peak == n-1 else 128))
    need(groups["peak"][0] >= max(groups["first"][0], groups["last"][0]))
    need(groups["peak"][0]*n >= ticks)
    for k in GROUPS[3:]:
        need(all(v <= t for v, t in zip(groups[k], total)))
    if peak == 0:
        need(groups["peak"] == groups["first"])
    if peak == n-1:
        need(groups["peak"] == groups["last"])
    result.update(short_n=short, grouped_ms=1000*ticks/hz, grouped_cycles=cycles,
                  outside_peak_ms=1000*(ticks-groups["peak"][0])/hz)
    return result


def eye_frames(rows, hz):
    g = defaultdict(lambda: defaultdict(list))
    for x in rows:
        if x.sequence:
            g[x.sequence][x.kind].append(x)
    for frame in loop_frames(rows, hz):
        q = frame["sequence"]
        if not g[q]["EyeSummary"] or frame["coverage"] != ALL:
            continue
        try:
            need(len(g[q]["EyeSummary"]) == 2)
            need(len(g[q]["EyeStage"]) == 2*len(STAGES) and len(g[q]["EyeBatch"]) == 2*len(GROUPS))
            eyes = [decode_eye(g[q], i, frame["render"], hz) for i in (1, 2)]
        except (ValueError, StopIteration):
            continue
        result = dict(frame, detail=int(bool(frame["render"] & 3)))
        for i, eye in enumerate(eyes, 1):
            result.update({"eye%d_" % i+k: v for k, v in eye.items()})
        result["equal_counts"] = int(all(eyes[0][k] == eyes[1][k] for k in WORK))
        result["difference_ms"] = result["eye1_ms"]-result["eye2_ms"]
        result["difference_cycles"] = result["eye1_cycles"]-result["eye2_cycles"]
        yield result


def eye_report(banks, hz, path=None):
    output = []
    for bank, rows in banks.items():
        masks = Counter(hex(x.cycles0) for x in rows if x.kind == "EyeSummary")
        if not masks:
            continue
        pairs = list(eye_frames(rows, hz))
        print(f"{bank} both eyes, {len(pairs)} complete ordinary pairs. Eye coverage {dict(masks)}, need 0x3f")
        for detail, label in enumerate(("control", "sampled")):
            subset = [x for x in pairs if x["detail"] == detail]
            if not subset:
                continue
            equivalent = [x for x in subset if x["equal_counts"]]
            print(f"  {label} {len(subset)}, same counts across eyes {len(equivalent)}")
            if equivalent:
                print("    same counts, median first minus second %.4f ms, %.0f cycles" %
                      (median(x["difference_ms"] for x in equivalent), median(x["difference_cycles"] for x in equivalent)))
            for i in (1, 2):
                key = f"eye{i}_"
                worst = max(subset, key=lambda x: x[key+"ms"])
                print(f"    eye {i} median {median(x[key+'ms'] for x in subset):.4f} ms, "
                      f"max {worst[key+'ms']:.4f} ms at sequence {worst['sequence']}, slowest group "
                      f"{worst[key+'peak_at']+1}/{worst[key+'batches']} {worst[key+'peak_ms']:.4f} ms, "
                      f"{worst[key+'peak_cycles']} cycles")
        output.extend(dict(bank=bank, **x) for x in pairs)
    if path:
        with path.open("x", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=list(dict.fromkeys(k for x in output for k in x)) or ["bank", "sequence"])
            writer.writeheader()
            writer.writerows(output)
