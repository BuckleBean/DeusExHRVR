"""Decoder for RenderPrepLog=3. Keep incomplete groups out of comparisons."""
import csv
from collections import Counter, defaultdict
from statistics import median

PHASES = ("submit", "resource_fence", "present_fence", "tick_exit", "tick_entry",
          "update_entry", "actors", "physics", "job_wait")
ALL = 0x1fff
SOURCE = ("other", "pixel", "vertex")


def only(rows):
    if len(rows) != 1:
        raise ValueError("missing or repeated event")
    return rows[0]


def need(ok):
    if not ok:
        raise ValueError("inconsistent interval")


def decode(g, following, builds, hz):
    def ms(ticks):
        return ticks * 1000 / hz

    cam = only(g["Camera"])
    nxt = only(following["Camera"])
    end = only(g["LoopGap"])
    offer = only(g["Offer"])
    draws, locks, creates = g["SceneDraw"], g["SceneLock"], g["SceneCreate"]
    need(cam.flags == nxt.flags == 1 and cam.sequence and offer.flags == 259 and end.b)
    need(cam.thread == nxt.thread == end.thread and cam.frame == end.frame)
    need(creates and len(locks) == len(draws) == 2*len(creates))
    need(all(x.thread == offer.thread and x.frame == offer.frame for x in draws+locks))
    need(not any(x.flags for x in locks))
    need(all(x.thread == cam.thread for x in creates))
    need([x.flags & 3 for x in draws] == [1]*len(creates) + [2]*len(creates))
    need(cam.end <= creates[0].start <= creates[-1].end <= end.start < end.end <= nxt.start)
    need(creates[-1].end <= draws[0].start <= draws[-1].end <= offer.start)
    need(0 < end.cycles0 <= end.cycles1 and not (end.flags & ~ALL))
    need(0 < (nxt.start-cam.start) <= hz//10)
    out = dict(sequence=cam.sequence, camera=cam.frame, render=offer.frame, hz=hz, qpc=cam.start,
               coverage=end.flags, camera_ms=ms(nxt.start-cam.start),
               post_camera_ms=ms(creates[0].start-cam.end),
               tail_ms=ms(nxt.start-creates[-1].end), measured_ms=ms(end.end-end.start),
               measured_cycles=end.cycles1-end.cycles0, before_hook_ms=ms(nxt.start-end.end),
               dispatch_ms=ms(draws[0].start-creates[-1].end), draw_to_camera_ms=ms(nxt.start-draws[0].start))
    parts = {}
    need(end.a == len(g["LoopPhase"]))
    for x in g["LoopPhase"]:
        i, n = x.flags & 65535, x.flags >> 16
        need(i < len(PHASES) and n and i not in parts and end.flags & (1 << i))
        need(x.thread == cam.thread and x.frame == cam.frame and x.serial < end.serial)
        need(end.start <= x.start <= x.end <= end.end and end.cycles0 <= x.cycles0 <= x.cycles1 <= end.cycles1)
        need(x.a <= x.end-x.start and x.b <= x.cycles1-x.cycles0)
        if n == 1:
            need(x.a == x.end-x.start and x.b == x.cycles1-x.cycles0)
        if i in (3, 4, 5):
            need(not x.a and not x.b)
        parts[i] = x
    for i, label in enumerate(PHASES):
        x = parts.get(i)
        out[label+"_n"] = x.flags >> 16 if x else 0
        if x:
            out[label+"_ms"] = ms(x.a)
            out[label+"_cycles"] = x.b
            out[label+"_begin_ms"] = ms(x.start-end.start)
            out[label+"_end_ms"] = ms(x.end-end.start)
    # Publish the disjoint split only for the normal sequence of boundaries.
    split = all(i in parts and parts[i].flags >> 16 == 1 for i in (0,3,4,5,6,7))
    if split:
        times = [end.start, parts[0].start, parts[0].end, parts[3].start, parts[4].start,
                 parts[5].start, parts[6].start, parts[6].end, parts[7].start, parts[7].end, end.end]
        split = times == sorted(times)
        for i in (1,2):
            if i in parts:
                need(parts[0].start <= parts[i].start <= parts[i].end <= parts[0].end)
        if split:
            labels = ("before_submit", "in_submit", "after_submit", "between_ticks", "before_update",
                      "before_actors", "in_actors", "before_physics", "in_physics", "after_physics")
            for label, left, right in zip(labels, times, times[1:]):
                out["split_"+label+"_ms"] = ms(right-left)
    out["split"] = int(split)
    for i, start in enumerate((draws[0], draws[len(creates)]), 1):
        prefix = "eye%d_" % i
        need(0 < start.cycles0 <= start.cycles1)
        out[prefix+"ms"] = ms(start.end-start.start)
        out[prefix+"cycles"] = start.cycles1-start.cycles0
        gpu = [x for x in g["GpuEye"] if x.flags == i and x.frame == offer.frame and x.b]
        if len(gpu) == 1:
            out[prefix+"gpu_ms"] = 1000*gpu[0].a/gpu[0].b
        header = only([x for x in g["ResourceEye"] if x.flags & 3 == i and x.flags & 4])
        need(header.flags == (i|4) and header.b == end.b and header.thread == start.thread)
        need(header.frame == start.frame and header.start == header.end == start.start)
        costs = [x for x in g["ResourceCost"] if x.a == start.start]
        need(header.a == len(costs))
        out[prefix+"later_groups"] = sum(1 for x in g["ResourceEye"] if x.flags & 3 == i and not x.flags & 4)
        seen = set()
        for x in costs:
            need(x.frame == start.frame and x.thread == start.thread and x.serial < header.serial)
            which, source = (x.flags >> 2) & 1, x.flags >> 3
            need(source < len(SOURCE) and x.flags & 3 == i and which not in seen and x.b)
            need(start.start <= x.start <= x.end <= start.end)
            need(x.end-x.start <= x.cycles0 <= start.end-start.start)
            need(x.cpu0 <= x.cycles1 <= start.cycles1-start.cycles0)
            seen.add(which)
            k = prefix + ("queue_" if which else "pending_")
            out[k+"n"] = x.b
            out[k+"ms"] = ms(x.cycles0)
            out[k+"cycles"] = x.cycles1
            out[k+"max_ms"] = ms(x.end-x.start)
            out[k+"max_cycles"] = x.cpu0
            out[k+"source"] = SOURCE[source]
            out[k+"ticket"] = x.cpu1
            # A dropped or evicted build is unknown. Never infer a hit from
            # timing alone. Queue requests may finish before worker creation.
            linked = builds.get((end.b,x.cpu1), [])
            if x.cpu1 and len(linked) == 1:
                j = linked[0]
                if (j.flags in (1,2) and j.cycles1 >= j.cycles0 > 0 and
                        (which or (j.end <= x.end and source in (0, j.flags)))):
                    out[k+"build_kind"] = SOURCE[j.flags]
                    out[k+"build_ms"] = ms(j.end-j.start)
                    out[k+"build_cycles"] = j.cycles1-j.cycles0
                    out[k+"build_overlap_ms"] = ms(max(0, min(j.end,x.end)-max(j.start,x.start)))
        for which, label in enumerate(("pending", "queue")):
            if which not in seen and end.flags & (512 << which):
                out[prefix+label+"_n"] = 0
                out[prefix+label+"_ms"] = 0
    return out


def loop_frames(rows, hz):
    groups = defaultdict(lambda: defaultdict(list))
    builds = defaultdict(list)
    for x in rows:
        if x.kind == "ResourceBuild":
            builds[x.a,x.frame].append(x)
        if x.sequence:
            groups[x.sequence][x.kind].append(x)
    changes = switches(rows)
    for q in sorted(groups):
        g = groups[q]
        if not g["LoopGap"] or q+1 not in groups:
            continue
        # Avoid crossing configuration changes, including off/on during play.
        if len(g["Camera"]) != 1 or len(groups[q+1]["Camera"]) != 1:
            continue
        left, right = g["Camera"][0].serial, groups[q+1]["Camera"][0].serial
        if left >= right or any(left < s < right for s in changes):
            continue
        try:
            yield decode(g, groups[q+1], builds, hz)
        except ValueError:
            continue


def switches(rows):
    return [x.serial for x in rows if x.kind in ("Begin","Stop")]


def loop_report(banks, hz, path=None):
    result = []
    for bank, rows in banks.items():
        expected = sum(x.kind == "LoopGap" for x in rows)
        if not expected:
            continue
        vals = list(loop_frames(rows,hz))
        usable = [x for x in vals if x["coverage"] == ALL]
        print(f"{bank} loop and resources: {len(usable)} full coverage, {len(vals)-len(usable)} partial, "
              f"{expected-len(vals)} unpaired, excluded or invalid. Masks {dict(Counter(hex(x['coverage']) for x in vals))}")
        if usable:
            print(f"  Ordered game-loop splits {sum(x['split'] for x in usable)} of {len(usable)}")
            for k in ("camera_ms","dispatch_ms","draw_to_camera_ms","between_ticks","actors_ms","physics_ms",
                      "resource_fence_ms","present_fence_ms","job_wait_ms","eye1_ms","eye2_ms",
                      "eye1_pending_ms","eye2_pending_ms","eye1_queue_ms","eye2_queue_ms"):
                key = "split_between_ticks_ms" if k == "between_ticks" else k
                samples = [x for x in usable if key in x]
                if samples:
                    peak = max(samples,key=lambda x:x[key])
                    print(f"  {key:27} n={len(samples)} median={median(x[key] for x in samples):.4f} "
                          f"max={peak[key]:.4f} sequence={peak['sequence']}")
        result.extend(dict(bank=bank, **x) for x in vals)
    if path:
        with path.open("x",newline="") as f:
            writer = csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for x in result for k in x)) or ["bank","sequence"])
            writer.writeheader()
            writer.writerows(result)
