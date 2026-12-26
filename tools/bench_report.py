#!/usr/bin/env python3
"""Summarize and compare v2d BENCH/PROF logs from PS Vita runs.

Inputs are device log files (ux0:data/<TITLE>/log.txt) containing lines such as:
  INFO: BENCH route=bunnymark count=5000 ... draw_avg_us=13310 ...
  INFO: BENCH load op=crc32 bytes=65536 iter=10 avg_us=123 ...
  INFO: PROF frame=300 enabled=1 samples=300 total_us_avg=... build=...
Multiple logs are treated as repeats of one configuration; the report shows median/min/max
per route metric. --baseline/--candidate compare two configurations and reject mismatched
routes/counts/rot/clocks/frames/hud/profiling conditions unless explicitly allowed.
"""
from __future__ import annotations

import argparse
import json
import re
import statistics
import sys
from collections import defaultdict
from pathlib import Path

KV_RE = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=([^\s]+)")

ROUTE_METRICS = [
    "draw_avg_us",
    "cpu_avg_us",
    "cpu_max_us",
    "wall_avg_ms",
    "fps",
    "draws",
    "vertices",
    "tex_sw",
    "prog_sw",
    "mix_avg_us",
    "mix_max_us",
    "xruns",
    "stream_underruns",
    "clipped",
]
INT_METRICS = {
    "draw_avg_us",
    "cpu_avg_us",
    "cpu_max_us",
    "draws",
    "vertices",
    "tex_sw",
    "prog_sw",
    "mix_avg_us",
    "mix_max_us",
    "xruns",
    "stream_underruns",
    "clipped",
    "frames",
    "count",
    "rot",
    "capped",
    "hud",
    "profiling",
}
COMPARE_CONDITIONS = ["frames", "capped", "clocks", "hud", "profiling"]


def _value(key: str, raw: str):
    if key in INT_METRICS:
        try:
            return int(float(raw))
        except ValueError:
            return raw
    try:
        if "." in raw or "e" in raw.lower():
            return float(raw)
        return int(raw)
    except ValueError:
        return raw


def parse_kv(line: str) -> dict:
    return {m.group(1): _value(m.group(1), m.group(2)) for m in KV_RE.finditer(line)}


def parse_log(path: Path) -> dict:
    data = {
        "path": str(path),
        "routes": [],
        "loads": [],
        "profs": [],
        "probe": [],
        "pacing": [],
        "final": [],
        "loadcheck": None,
    }
    for line in path.read_text(errors="replace").splitlines():
        pos = line.find("BENCH ")
        if pos >= 0:
            body = line[pos:]
            if body.startswith("BENCH route="):
                data["routes"].append(parse_kv(body))
            elif body.startswith("BENCH load "):
                data["loads"].append(parse_kv(body))
            elif body.startswith("BENCH probe:"):
                data["probe"].append(parse_kv(body))
            elif body.startswith("BENCH pacing:"):
                data["pacing"].append(parse_kv(body))
            elif body.startswith("BENCH final "):
                data["final"].append(parse_kv(body))
            elif body.startswith("BENCH loadcheck "):
                data["loadcheck"] = parse_kv(body).get("ok")
            continue
        pos = line.find("PROF ")
        if pos >= 0 and "frame=" in line[pos:]:
            data["profs"].append(parse_kv(line[pos:]))
    return data


def route_key(route: dict) -> tuple:
    return (route.get("route"), route.get("count"), route.get("rot"))


def sum_runs(logs: list[Path]) -> dict:
    all_parsed = [parse_log(p) for p in logs]
    parsed = [p for p in all_parsed if p["routes"] or p["loads"] or p["profs"]]
    if not parsed:
        parsed = all_parsed
    routes: dict[tuple, dict] = {}
    order: list[tuple] = []
    for run in parsed:
        per_key = {}
        for r in run["routes"]:
            key = route_key(r)
            if key not in routes:
                routes[key] = {"condition": {}, "values": defaultdict(list)}
                order.append(key)
            per_key[key] = r
            cond = routes[key]["condition"]
            for ck in COMPARE_CONDITIONS:
                if ck in r:
                    cond.setdefault(ck, r[ck])
            for m in ROUTE_METRICS:
                if m in r:
                    routes[key]["values"][m].append(r[m])
        # Include routes absent from this run so condition mismatch surfaces elsewhere.
        for key in order:
            if key not in per_key:
                routes[key]["values"]["_missing_runs"].append(run["path"])
    loads: dict[str, dict] = {}
    for run in parsed:
        for l in run["loads"]:
            op = l.get("op")
            if op not in loads:
                loads[op] = {"values": defaultdict(list), "bytes": l.get("bytes"),
                             "iter": l.get("iter")}
            for m in ("avg_us", "min_us", "max_us"):
                if m in l:
                    loads[op]["values"][m].append(l[m])
    return {"runs": len(parsed), "routes": routes, "route_order": order, "loads": loads,
            "parsed": parsed}


def stats_for(values: list) -> dict:
    nums = [v for v in values if isinstance(v, (int, float))]
    if not nums:
        return {"median": None, "min": None, "max": None, "n": 0}
    return {
        "median": statistics.median(nums),
        "min": min(nums),
        "max": max(nums),
        "n": len(nums),
    }


def fmt_num(v):
    if v is None:
        return "-"
    if isinstance(v, float):
        if abs(v - round(v)) < 1e-9:
            return str(int(round(v)))
        return f"{v:.2f}"
    return str(v)


def route_condition(summary: dict, key: tuple) -> dict:
    return summary["routes"][key]["condition"]


def compare_summaries(base: dict, cand: dict, allow_mismatch: bool) -> tuple[list[str], list[dict]]:
    errors: list[str] = []
    rows: list[dict] = []
    bkeys = set(base["routes"].keys())
    ckeys = set(cand["routes"].keys())
    if bkeys != ckeys:
        errors.append(
            f"route set mismatch: baseline-only={sorted(map(str, bkeys - ckeys))} "
            f"candidate-only={sorted(map(str, ckeys - bkeys))}"
        )
    for key in sorted(bkeys & ckeys, key=str):
        bcond = route_condition(base, key)
        ccond = route_condition(cand, key)
        for ck in COMPARE_CONDITIONS:
            if ck in bcond and ck in ccond and bcond[ck] != ccond[ck]:
                msg = f"route {key}: condition {ck} mismatch baseline={bcond[ck]} candidate={ccond[ck]}"
                (print(f"warning: {msg}") if allow_mismatch else errors.append(msg))
        for m in ROUTE_METRICS:
            bv = stats_for(list(base["routes"][key]["values"].get(m, [])))
            cv = stats_for(list(cand["routes"][key]["values"].get(m, [])))
            if bv["median"] is None or cv["median"] is None:
                continue
            delta = cv["median"] - bv["median"]
            pct = (delta / bv["median"] * 100.0) if bv["median"] else 0.0
            rows.append({"route": key, "metric": m, "baseline": bv, "candidate": cv,
                         "delta": delta, "delta_pct": pct})
    # Load benchmark ops
    if set(base["loads"]) != set(cand["loads"]):
        errors.append(
            f"load op set mismatch: baseline-only={sorted(set(base['loads']) - set(cand['loads']))} "
            f"candidate-only={sorted(set(cand['loads']) - set(base['loads']))}"
        )
    for op in sorted(set(base["loads"]) & set(cand["loads"])):
        bv = stats_for(list(base["loads"][op]["values"].get("avg_us", [])))
        cv = stats_for(list(cand["loads"][op]["values"].get("avg_us", [])))
        if bv["median"] is None or cv["median"] is None:
            continue
        delta = cv["median"] - bv["median"]
        pct = (delta / bv["median"] * 100.0) if bv["median"] else 0.0
        rows.append({"route": ("load", op), "metric": "avg_us", "baseline": bv,
                     "candidate": cv, "delta": delta, "delta_pct": pct})
    return errors, rows


def render_table(summary: dict) -> str:
    lines = [f"Runs: {summary['runs']}"]
    for key in summary["route_order"]:
        route, count, rot = key
        vals = summary["routes"][key]["values"]
        lines.append(f"\nroute={route} count={count} rot={rot}")
        cond = summary["routes"][key]["condition"]
        if cond:
            lines.append("  conditions: " + " ".join(f"{k}={v}" for k, v in sorted(cond.items())))
        for m in ROUTE_METRICS:
            if m not in vals:
                continue
            st = stats_for(list(vals[m]))
            lines.append(
                f"  {m:16s} median={fmt_num(st['median']):>10s} "
                f"min={fmt_num(st['min']):>10s} max={fmt_num(st['max']):>10s} n={st['n']}"
            )
    if summary["loads"]:
        lines.append("\nload-time ops (avg_us)")
        for op, info in summary["loads"].items():
            st = stats_for(list(info["values"].get("avg_us", [])))
            lines.append(
                f"  {op:20s} median={fmt_num(st['median']):>10s} "
                f"min={fmt_num(st['min']):>10s} max={fmt_num(st['max']):>10s} "
                f"bytes={info['bytes']} iter={info['iter']}"
            )
    return "\n".join(lines) + "\n"


def render_json(summary: dict) -> str:
    out = {"runs": summary["runs"], "routes": [], "loads": {}}
    for key in summary["route_order"]:
        route, count, rot = key
        vals = summary["routes"][key]["values"]
        entry = {
            "route": route,
            "count": count,
            "rot": rot,
            "conditions": summary["routes"][key]["condition"],
            "metrics": {
                m: stats_for(list(vals[m])) for m in ROUTE_METRICS if m in vals
            },
        }
        out["routes"].append(entry)
    for op, info in summary["loads"].items():
        out["loads"][op] = {
            "bytes": info["bytes"],
            "iter": info["iter"],
            "metrics": {
                m: stats_for(list(info["values"][m])) for m in ("avg_us", "min_us", "max_us")
            },
        }
    return json.dumps(out, indent=2) + "\n"


def render_csv(summary: dict) -> str:
    import csv
    import io

    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow(["route", "count", "rot", "metric", "median", "min", "max", "n"])
    for key in summary["route_order"]:
        route, count, rot = key
        vals = summary["routes"][key]["values"]
        for m in ROUTE_METRICS:
            if m not in vals:
                continue
            st = stats_for(list(vals[m]))
            w.writerow([route, count, rot, m, st["median"], st["min"], st["max"], st["n"]])
    for op, info in summary["loads"].items():
        st = stats_for(list(info["values"].get("avg_us", [])))
        w.writerow(["load", op, "", "avg_us", st["median"], st["min"], st["max"], st["n"]])
    return buf.getvalue()


def render_compare_rows(rows: list[dict], as_json: bool) -> str:
    if as_json:
        return json.dumps(
            [
                {
                    "route": list(r["route"]),
                    "metric": r["metric"],
                    "baseline": r["baseline"],
                    "candidate": r["candidate"],
                    "delta": r["delta"],
                    "delta_pct": r["delta_pct"],
                }
                for r in rows
            ],
            indent=2,
        ) + "\n"
    lines = ["route/metric                 baseline(med[min..max])   candidate(med[min..max])   delta     delta%"]
    for r in rows:
        b, c = r["baseline"], r["candidate"]
        rk = "/".join(str(x) for x in r["route"])
        label = f"{rk}/{r['metric']}"
        lines.append(
            f"{label:28s} {fmt_num(b['median']):>9s}[{fmt_num(b['min'])}..{fmt_num(b['max'])}] "
            f"{fmt_num(c['median']):>9s}[{fmt_num(c['min'])}..{fmt_num(c['max'])}] "
            f"{r['delta']:+10.2f} {r['delta_pct']:+8.2f}%"
        )
    return "\n".join(lines) + "\n"


def self_test() -> int:
    import tempfile

    base1 = "\n".join([
        "INFO: BENCH route=bunnymark count=5000 rot=1 capped=1 clocks=444/222/222/166 frames=300 "
        "cpu_avg_us=12000 cpu_min_us=10000 cpu_max_us=15000 draw_avg_us=10000 wall_avg_ms=16.6 "
        "fps=60.0 draws=10 vertices=20 tex_sw=1 prog_sw=1 hud=0 profiling=0 build=v2d-a",
        "INFO: BENCH route=audio_mix count=4 rot=0 capped=1 clocks=444/222/222/166 frames=300 "
        "cpu_avg_us=5000 cpu_min_us=4000 cpu_max_us=6000 draw_avg_us=50 wall_avg_ms=16.6 "
        "fps=60.0 draws=2 vertices=4 tex_sw=0 prog_sw=0 hud=0 profiling=0 mix_avg_us=700 "
        "mix_max_us=1200 xruns=0 stream_underruns=0 clipped=0 build=v2d-a",
        "INFO: BENCH load op=crc32 bytes=65536 iter=10 avg_us=100 min_us=90 max_us=120",
        "INFO: BENCH loadcheck ok=1",
    ]) + "\n"
    base2 = base1.replace("draw_avg_us=10000", "draw_avg_us=11000").replace(
        "avg_us=100 min_us=90 max_us=120", "avg_us=110 min_us=100 max_us=130"
    )
    cand = (base1.replace("draw_avg_us=10000", "draw_avg_us=8000").replace(
        "avg_us=100 min_us=90 max_us=120", "avg_us=80 min_us=70 max_us=90"
    )).replace("build=v2d-a", "build=v2d-b")
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        (td / "b1.log").write_text(base1)
        (td / "b2.log").write_text(base2)
        (td / "c1.log").write_text(cand)
        bsum = sum_runs([td / "b1.log", td / "b2.log"])
        csum = sum_runs([td / "c1.log"])
        key = ("bunnymark", 5000, 1)
        st = stats_for(list(bsum["routes"][key]["values"]["draw_avg_us"]))
        assert st["median"] == 10500.0, st
        assert st["min"] == 10000 and st["max"] == 11000, st
        assert bsum["runs"] == 2 and csum["runs"] == 1
        errors, rows = compare_summaries(bsum, csum, allow_mismatch=False)
        assert not errors, errors
        draw = [r for r in rows if r["route"] == key and r["metric"] == "draw_avg_us"][0]
        assert abs(draw["delta"] - (-2500.0)) < 1e-6, draw
        assert abs(draw["delta_pct"] - (-23.8095)) < 0.01, draw
        # Mismatched clock must be rejected.
        bad = cand.replace("clocks=444/222/222/166", "clocks=333/222/111/111")
        (td / "bad.log").write_text(bad)
        errors2, _ = compare_summaries(bsum, sum_runs([td / "bad.log"]), allow_mismatch=False)
        assert errors2 and "clocks" in errors2[0], errors2
        # Missing route must be rejected.
        missing = "\n".join(line for line in cand.splitlines() if "route=audio_mix" not in line)
        (td / "missing.log").write_text(missing)
        errors3, _ = compare_summaries(bsum, sum_runs([td / "missing.log"]), allow_mismatch=False)
        assert errors3 and "route set mismatch" in errors3[0], errors3
        assert "bunnymark" in render_table(bsum)
        assert '"runs": 2' in render_json(bsum)
        assert "load,crc32" in render_csv(bsum)
        assert "delta%" in render_compare_rows(rows, as_json=False)
    print("bench_report self-test: ok")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("logs", nargs="*", help="log files to summarize")
    ap.add_argument("--baseline", nargs="+", help="baseline log files (with --candidate)")
    ap.add_argument("--candidate", nargs="+", help="candidate log files (with --baseline)")
    ap.add_argument("--format", choices=["table", "json", "csv"], default="table")
    ap.add_argument("--out", help="write output to file")
    ap.add_argument("--allow-condition-differences", action="store_true",
                    help="warn instead of failing on differing route/clock/hud conditions")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        try:
            return self_test()
        except AssertionError as exc:
            print(f"bench_report self-test: FAIL: {exc}", file=sys.stderr)
            return 1
    if args.baseline or args.candidate:
        if not (args.baseline and args.candidate):
            ap.error("--baseline and --candidate must be given together")
        bsum = sum_runs([Path(p) for p in args.baseline])
        csum = sum_runs([Path(p) for p in args.candidate])
        errors, rows = compare_summaries(bsum, csum, args.allow_condition_differences)
        if errors:
            for e in errors:
                print(f"error: {e}", file=sys.stderr)
            return 2
        text = render_compare_rows(rows, args.format == "json")
    else:
        if not args.logs:
            ap.error("provide log files or --baseline/--candidate or --self-test")
        summary = sum_runs([Path(p) for p in args.logs])
        if args.format == "json":
            text = render_json(summary)
        elif args.format == "csv":
            text = render_csv(summary)
        else:
            text = render_table(summary)
    if args.out:
        Path(args.out).write_text(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
