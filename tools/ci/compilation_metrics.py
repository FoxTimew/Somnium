#!/usr/bin/env python3
"""Measure cache requests around each preset, before long non-compiling proofs.
Keep raw counters so restarts and non-cacheable requests cannot masquerade as hits.
"""
import json
import os
from pathlib import Path
import subprocess


def snapshot(environment):
    return json.loads(subprocess.check_output(
        ["sccache", "--show-stats", "--stats-format=json"], env=environment, text=True))


def difference(before, after):
    def counters(report):
        stats = report["stats"]
        return {"requests": stats["compile_requests"],
                "hits": sum(stats["cache_hits"]["counts"].values()),
                "misses": sum(stats["cache_misses"]["counts"].values()),
                "non_cacheable": stats["requests_not_cacheable"],
                "failures": stats["compile_fails"]}
    left, right = counters(before), counters(after)
    delta = {name: right[name] - left[name] for name in left}
    if any(value < 0 for value in delta.values()):
        raise RuntimeError("sccache restarted during the measured build; counters are invalid")
    total = delta["hits"] + delta["misses"]
    delta["hit_percent"] = round(100 * delta["hits"] / total, 2) if total else None
    delta["hit_request_percent"] = (round(100 * delta["hits"] / delta["requests"], 2)
                                    if delta["requests"] else None)
    previous = before["stats"].get("not_cached", {})
    current = after["stats"].get("not_cached", {})
    delta["non_cacheable_reasons"] = {reason: current.get(reason, 0) - previous.get(reason, 0)
        for reason in sorted(previous.keys() | current.keys())
        if current.get(reason, 0) != previous.get(reason, 0)}
    return delta


def write_report(path, before, after, *, preset, jobs, seconds):
    report = {"preset": preset, "jobs": jobs, "seconds": seconds,
              "logical_cpus": os.cpu_count(), "delta": difference(before, after),
              "before": before, "after": after}
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return report
