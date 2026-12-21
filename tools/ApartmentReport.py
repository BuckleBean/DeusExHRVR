"""Summarize one or more ApartmentTimingLog captures. All time columns in the report are ms."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

SECTORS = ("TV", "TV/windows", "windows", "windows/couch", "couch",
           "couch/side", "side", "side/TV", "unknown")
GPU = ("baseGPU", "roomGPU", "reflectGPU", "uploadGPU")
CPU = ("gap", "producer", "signalToOffer", "hostWait", "transfer", "waitXR", "setup",
       "nativeWait", "nativeCPU", "roomWait", "roomCPU", "uiCPU", "endXR", "total")


def read(path):
    groups = defaultdict(list)
    with Path(path).open(encoding="ascii", newline="") as f:
        header = f.readline()
        if not header.startswith("# apartment v1 qpcHz="):
            raise ValueError(f"{path} has no apartment v1 header")
        hz = int(header.split("qpcHz=")[1].split()[0])
        for line in csv.DictReader(f):
            if None in line or None in line.values():
                raise ValueError(f"Incomplete row in {path}. Read after closing the game.")
            r = {k: int(v) for k, v in line.items()}
            group = groups[(r["game"], r["visit"])]
            if group and r["frame"] <= group[-1]["frame"]:
                raise ValueError("Frame order changed")
            if group and r["frame"] == group[-1]["frame"] + 1:
                prev = group[-1]
                if r["fresh"] and r["source"] == prev["source"]+1 and r["offerQpc"]:
                    for key, stamp in (("signalToOffer", "signalQpc"), ("producer", "offerQpc")):
                        if prev[stamp] and r["offerQpc"] > prev[stamp]:
                            r[key] = (r["offerQpc"]-prev[stamp])*1e6/hz
            group.append(r)
    return groups


def summary(rows):
    gaps = [r for r in rows if r["gap"] and r["period"]]
    longer = sum(r["gap"] > 1.5*r["period"] for r in gaps)
    out = dict(n=len(rows), repeated=sum(not r["fresh"] for r in rows),
               longGaps=longer, gpu=sum(r["valid"] for r in rows),
               reused=sum(r["reused"] for r in rows))
    for key in CPU+GPU:
        values = [r[key]/1000 for r in rows if key in r and
                  (key not in GPU or r["valid"]) and
                  (key != "gap" or r["gap"]) and (key != "transfer" or r["offerQpc"])]
        out[key+"50"] = round(median(values), 3) if values else "-"
        out[key+"95"] = round(quantiles(values,n=100,method="inclusive")[94],3) if len(values)>1 else "-"
    return out


def report(path, seconds=False):
    print(path)
    for (game, visit), rows in read(path).items():
        print(f"game {game}  visit {visit}  {rows[-1]['elapsed']/1000:.2f} s  "
              f"lost log rows {rows[-1]['lost']}  no room {sum(not r['room'] for r in rows)}  "
              f"XR skipped {sum(not r['should'] for r in rows)}  end errors {sum(not r['ok'] for r in rows)}")
        print("all frames", summary(rows))
        groups = defaultdict(list)
        for r in rows:
            if seconds:
                groups[f"second {r['elapsed']//1000:05}"].append(r)
            if not (r['room'] and r['should'] and r['ok'] and r['focused'] and r['elapsed']>=500 and r['panel']==1):
                continue
            label = f"{r['width']}x{r['height']} {r['samples']}x flags={r['options']} {SECTORS[r['sector']]} "
            groups[label+("turn" if r["moving"] else "hold")].append(r)
        for key, block in sorted(groups.items()):
            print(key, summary(block))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("files", nargs="+", type=Path)
    p.add_argument("--seconds", action="store_true", help="also show every visit by second including startup and UI")
    args = p.parse_args()
    for item in args.files:
        report(item, args.seconds)
