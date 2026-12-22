"""RenderPrepLog=5. Export only complete pairs. Treat absent passes as unknown."""
import csv
from collections import Counter, defaultdict
from statistics import median
from EyeStageReport import eye_frames
from LoopTimingReport import need, only

MODES = ("control", "timers", "counters")
NAMES = ("", "ao", "light", "bloom")


def decode(frame, g, hz):
    h = only(g["PassSummary"])
    scene = only(g["GpuScene"])
    mode = {0: 1, 3: 2}.get(frame["render"] % 7, 0)
    draws = g["SceneDraw"]
    need(h.flags == mode and h.b == only(g["LoopGap"]).b and h.a == scene.b > 0)
    need(h.thread == scene.thread == draws[0].thread and frame["render"] == h.frame == scene.frame)
    need(h.start == scene.start and h.end == scene.end and h.serial > scene.serial)
    need(scene.flags == (len(draws) << 8 | 3) and len(draws) == h.cycles1 <= 24)
    runs = g["PassRun"]
    need(len(runs) == h.cycles0 <= 16 and (mode or not runs))
    result = dict(frame, probe=MODES[mode], scene_gpu_ms=1000*scene.a/h.a, runs=len(runs))
    # These rows arrive at different times. Missing observations stay blank.
    for key, kind in [("ready", "GpuReady"), ("release", "Release")]:
        if len(g[kind]) == 1 and g[kind][0].frame == h.frame:
            result[key] = g[kind][0].flags
    if len(g["Event"]) == 1 and g["Event"][0].frame == h.frame:
        result["rendered_pose_id"] = g["Event"][0].b
    groups = defaultdict(list)
    previous = h.start
    for i, r in enumerate(runs):
        eye, part, index = r.flags & 3, (r.flags >> 2) & 3, (r.flags >> 8) & 255
        need(eye in (1, 2) and part and index < len(draws))
        need(r.flags == (i << 16 | index << 8 | part << 2 | eye))
        draw = draws[index]
        need(eye == (draw.flags & 3) and r.thread == h.thread and r.frame == h.frame)
        need(draw.start <= r.start <= r.end <= draw.end and previous <= r.start <= r.end <= h.end)
        need(scene.serial < r.serial < h.serial and r.b == h.a and r.cycles0)
        need(0 < (r.cycles1 & 65535) <= 16384 and 0 < (r.cycles1 >> 16 & 65535) <= 16384)
        need(0 < r.cycles1 >> 32 <= 32 and (mode == 2 or not (r.cpu0 or r.cpu1)))
        groups[eye, part].append(r)
        previous = r.end
    need(sum(r.a for r in runs) <= scene.a)
    for (eye, part), rows in groups.items():
        prefix = f"eye{eye}_{NAMES[part]}_"
        result[prefix+"gpu_ms"] = sum(r.a for r in rows)*1000/h.a
        result[prefix+"issue_ms"] = sum(r.end-r.start for r in rows)*1000/hz
        result[prefix+"states"] = sum(r.cycles0 for r in rows)
        result[prefix+"runs"] = len(rows)
        result[prefix+"targets"] = " ".join(
            f"{r.cycles1 & 65535}x{r.cycles1 >> 16 & 65535}@{r.cycles1 >> 32}" for r in rows)
        if mode == 2:
            result[prefix+"ps"] = sum(r.cpu0 for r in rows)
            result[prefix+"primitives"] = sum(r.cpu1 for r in rows)
    for part, name in enumerate(NAMES[1:], 1):
        if groups[1, part] and groups[2, part]:
            for field in (["gpu_ms", "ps"] if mode == 2 else ["gpu_ms"]):
                result[name+"_"+field] = sum(result[f"eye{i}_{name}_{field}"] for i in (1, 2))
    return result


def paired(rows, hz):
    groups = defaultdict(lambda: defaultdict(list))
    for r in rows:
        if r.sequence:
            groups[r.sequence][r.kind].append(r)
    for frame in eye_frames(rows, hz):
        try:
            yield decode(frame, groups[frame["sequence"]], hz)
        except ValueError:
            continue


def pass_report(banks, hz, path=None):
    output = []
    for bank, rows in banks.items():
        markers = Counter(r.flags >> 8 for r in rows if r.kind == "PassSummary")
        if not markers:
            continue
        data = list(paired(rows, hz))
        print(f"  {bank} pass status {dict(markers)}, complete pairs {dict(Counter(x['probe'] for x in data))}")
        for mode in MODES[1:]:
            for name in NAMES[1:]:
                values = [x[name+"_gpu_ms"] for x in data if x["probe"] == mode and name+"_gpu_ms" in x]
                if values:
                    print(f"    {mode} {name} both eyes, {len(values)} pairs, median {median(values):.4f} ms")
        output.extend(dict(bank=bank, **x) for x in data)
    if path:
        fields = sorted({k for x in output for k in x})
        with path.open("x", newline="") as f:
            writer = csv.DictWriter(f, fields or ["bank", "sequence", "render", "probe"])
            writer.writeheader()
            writer.writerows(output)
