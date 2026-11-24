"""Measure first Toolkit frame and peak RSS in one shared Wayland session."""

import argparse
import os
from pathlib import Path
from statistics import median
import subprocess
from time import monotonic_ns


def launch(label, args, probe):
    environment = {
        **os.environ,
        "LC_ALL": "en_US.UTF-8",
        "LANGUAGE": "",
        "LD_PRELOAD": str(probe.resolve()),
        "PLAINROOT_PROFILE_START_NS": str(monotonic_ns()),
    }
    environment.pop("PLAINROOT_PROFILE_HOLD", None)
    output = subprocess.run(args, env=environment, timeout=15,
                            capture_output=True, text=True)
    if output.returncode:
        raise RuntimeError(f"{label} exited with {output.returncode}: {output.stderr.strip()}")
    marker, = [line for line in output.stdout.splitlines() if line.startswith("first_frame ")]
    _, milliseconds, kib, *viewport = marker.split()
    sample = float(milliseconds), int(kib) / 1024, tuple(viewport)
    print(label, *marker.split()[1:], flush=True)
    return sample


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("nested_form")
    parser.add_argument("nested_lua")
    parser.add_argument("generated_ide")
    parser.add_argument("handwritten_ide")
    args = parser.parse_args()
    fixtures = {
        "nested-handwritten": [args.nested_form, "handwritten"],
        "nested-cpp": [args.nested_form, "cpp"],
        "nested-lua": [args.nested_form, "lua", args.nested_lua],
        "ide-handwritten": [args.handwritten_ide],
        "ide-cpp": [args.generated_ide],
    }
    for name, command in fixtures.items():
        launch("warmup-" + name, command, args.probe)

    results = {name: [] for name in fixtures}
    variants = list(fixtures)
    for rotation in range(len(variants)):
        for name in variants[rotation:] + variants[:rotation]:
            results[name].append(launch(name, fixtures[name], args.probe))

    viewports = {sample[2] for samples in results.values() for sample in samples}
    if viewports != {("1366", "768", "1.00")}:
        parser.exit(1, f"Unexpected window sizes or scales: {viewports}\n")
    print("case median_ms min_ms max_ms median_MiB min_MiB max_MiB")
    for name, samples in results.items():
        durations, rss, _ = zip(*samples)
        print(name, *(f"{number:.1f}" for number in (
            median(durations), min(durations), max(durations),
            median(rss), min(rss), max(rss))))


if __name__ == "__main__":
    main()
