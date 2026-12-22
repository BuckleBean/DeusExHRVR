"""Read a bounded DeusExHRVR-shop-*.bin diagnostic. Does not access the game."""
import argparse
from collections import Counter, namedtuple
from pathlib import Path
import struct

ROW = struct.Struct("<12I4f40s32s32s32s24s")
assert ROW.size == 224
Record = namedtuple("Record", "serial tick tag frame flags age detail missed scene left right tracking "
                              "a0 b0 a1 b1 result eye0 eye1 source transfer")
# DeviceStatus::Outcome, numeric in hand-submission events.
HANDS = ("unknown queued already unsupported inactive suspended far no-sample no-grip "
         "other-view stale-page wrong-player wrong-pose owner instance model skeleton "
         "masks allocation bones palette in-progress skipped-copy").split()
ENTRY = "unknown no-held-dialogue conversation-changed screen-mode camera-mode other-page".split()


def read(path):
    data = Path(path).read_bytes()
    if len(data) != ROW.size * 4096:
        raise ValueError("Unexpected shop recording size")
    records = []
    for index, fields in enumerate(ROW.iter_unpack(data)):
        if fields[0] and (fields[0] - 1) % 4096 == index:
            text = [v.split(b"\0", 1)[0].decode("ascii") for v in fields[16:]]
            records.append(Record(*fields[:16], *text))
    return sorted(records)


def explain(records):
    if not records:
        yield "No completed records"
        return
    start = records[0].tick
    missing = records[-1].serial - records[0].serial + 1 - len(records)
    yield (f"{len(records)} records, {records[0].serial - 1} overwritten, "
           f"{missing} gaps, {records[-1].missed} contended writes")
    summary = Counter()
    count = 0
    for r in records:
        ms = (r.tick - start) & 0xffffffff
        if r.transfer:
            count += 1
            summary[(r.tag, r.result, r.transfer, r.eye0, r.eye1, r.source)] += 1
            continue
        detail = r.detail
        names = HANDS if r.result == "hand-submission" else ENTRY if r.result == "waiting-for-entry" else ()
        if detail < len(names):
            detail = names[detail]
        yield f"{ms:>6} ms  tag {r.tag}  {r.result}  frame {r.frame}  detail {detail}  flags {r.flags}"
    yield f"{count} presentation attempts"
    for (tag, decision, transfer, left, right, source), n in summary.most_common():
        yield (f"{n:>6}  tag {tag}  {decision}  {transfer}  "
               f"left {left or '-'}  right {right or '-'}  source {source or '-'}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("--all", action="store_true", help="Print every record including projections and image ages")
    args = parser.parse_args()
    for path in args.files:
        print(path.name)
        rows = read(path)
        for line in explain(rows):
            print(line)
        if args.all:
            for row in rows:
                print(row)
