"""Check both outputs from WorldPassChecks, including invalid-pair handling."""
import csv
from pathlib import Path
import sys
import tempfile
from SlowFrameReport import read
from WorldPassReport import paired, pass_report


def check(path):
    meta, banks = read(path)
    rows = banks["rolling0"]
    hz = meta["hz"]
    pairs = list(paired(rows, hz))
    controls = [x for x in pairs if x["probe"] == "control"]
    timers = [x for x in pairs if x["probe"] == "timers"]
    stats = [x for x in pairs if x["probe"] == "counters"]
    assert controls and timers and stats
    assert all(not x["runs"] and "ao_gpu_ms" not in x for x in controls)
    assert all(x["runs"] == 8 and x["equal_counts"] for x in stats+timers)
    for x in stats+timers:
        assert ("ao_ps" in x) == (x["probe"] == "counters")
        for eye in (1, 2):
            k = f"eye{eye}_"
            assert x[k+"light_states"] == 3 and x[k+"light_runs"] == 2
            assert x[k+"ao_targets"] == "64x32@1"
            assert x[k+"light_targets"] == "128x64@1 128x64@1"
            assert x[k+"bloom_targets"] == "128x64@1"
            if x["probe"] == "counters":
                assert x[k+"bloom_ps"] >= 128*64 and x[k+"ao_ps"] >= 64*32
                assert x[k+"light_primitives"] == 3
        assert sum(x[n+"_gpu_ms"] for n in ("ao", "light", "bloom")) <= x["scene_gpu_ms"]+1e-10
    q = stats[-1]["sequence"]
    subset = [r for r in rows if r.sequence in (q, q+1)]
    assert next(paired(subset, hz))["sequence"] == q
    for kind, changes in (
        ("PassSummary", [{"flags": 1}, {"flags": 512 << 8 | 2}, {"b": 0}, {"cycles0": 0}, {"thread": 0}]),
        ("PassRun", [{"flags": 1}, {"start": 0}, {"b": 1}, {"cycles1": 0}, {"a": 2**62}, {"frame": 0}]),
        ("Offer", [{"flags": 259 | 65536}]), ("Camera", [{"flags": 3}]), ("GpuScene", [{"flags": 3}])):
        i = next(i for i, r in enumerate(subset) if r.kind == kind and r.sequence == q)
        row = subset[i]
        for replacement in [[], [row, row]]+[[row._replace(**d)] for d in changes]:
            assert not list(paired(subset[:i]+replacement+subset[i+1:], hz)), (kind, replacement)
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder)/"test.csv"
        pass_report({"rolling0": rows}, hz, out)
        with out.open(newline="") as f:
            assert len(list(csv.DictReader(f))) == len(pairs)
        try:
            pass_report({}, hz, out)
            assert False
        except FileExistsError:
            pass
    print("PASS", path, "matched pairs", len(pairs), "scope, capture, switches, invalid data, duplicate and missing rows, CSV protection")


for name in sys.argv[1:]:
    check(name)
