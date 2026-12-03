"""Measure the Settings form edit in an existing Wayland session."""

import argparse
from hashlib import sha256
import math
import os
from pathlib import Path
from shutil import which
from statistics import median
import subprocess
from tempfile import TemporaryDirectory


def marker(output, name, fields):
    matches = [line.split()[1:] for line in output.splitlines() if line.startswith(name + " ")]
    if len(matches) != 1 or len(matches[0]) != fields:
        raise ValueError(f"Expected one {name} record with {fields} fields")
    return matches[0]


def launch(command, environment, expected_size, measure_display):
    result = subprocess.run(command, env=environment, capture_output=True, text=True, timeout=15)
    print(result.stdout, end="", flush=True)
    if result.returncode:
        raise ValueError(f"Designer exited with status {result.returncode}\n{result.stderr.strip()}")

    width, height, scale = marker(result.stdout, "edit_viewport", 3)
    if (int(width), int(height)) != expected_size or float(scale) != 1.0:
        raise ValueError(f"Expected {expected_size[0]}x{expected_size[1]} at scale 1, got {width}x{height} at {scale}")

    emit, submit, rss = map(float, marker(result.stdout, "edit_frame", 3))
    values = {"commands_ms": emit, "vulkan_ms": submit, "peak_rss_MiB": rss / 1024}
    if measure_display:
        display, = marker(result.stdout, "edit_display", 1)
        try:
            values["display_ms"] = float(display)
        except ValueError as error:
            raise ValueError(f"Compositor feedback was {display}") from error
        sequence, = marker(result.stdout, "edit_presentation", 1)
        if int(sequence) <= 0:
            raise ValueError("Compositor feedback does not name the committed frame")
        if values["display_ms"] < emit:
            raise ValueError("Compositor timestamp precedes the edited UI commands")
    if any(not math.isfinite(value) or value <= 0 for value in values.values()) or submit < emit:
        raise ValueError("Invalid edit timings or peak memory")
    return values


def describe_run(args):
    for name in ("sys_vendor", "product_name"):
        path = Path("/sys/class/dmi/id") / name
        if path.is_file():
            print(name, path.read_text().strip())
    if args.compositor:
        print("compositor", args.compositor)
    for name, path in (("designer", args.designer), ("probe", args.probe), ("fixture", args.design)):
        print("artifact_sha256", name, sha256(path.read_bytes()).hexdigest())
    if pkg_config := which("pkg-config"):
        for package in ("plainroot-toolkit", "plainroot-ui", "plainroot-render", "plainroot-gfx-vulkan"):
            version = subprocess.run([pkg_config, "--modversion", package], capture_output=True, text=True, check=False)
            print("sdk_pkg_config", package, version.stdout.strip() if version.returncode == 0 else "unavailable")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("designer", type=Path, help="staged Designer executable")
    parser.add_argument("probe", type=Path, help="compiled edit_preview.so")
    parser.add_argument("design", type=Path, help="Settings JSON fixture")
    parser.add_argument("--size", nargs=2, type=int, metavar=("WIDTH", "HEIGHT"), required=True)
    parser.add_argument("--display", action="store_true", help="require compositor feedback for every sample")
    parser.add_argument("--compositor", help="compositor name, version, and output description for the result log")
    args = parser.parse_args()
    command = [str(args.designer.resolve()), str(args.design.resolve())]
    width, height = args.size
    if not all(0 < dimension < 2**31 for dimension in (width, height)):
        parser.error("--size dimensions must fit positive Wayland logical coordinates")
    expected_size = (width, height)
    environment = {
        **os.environ,
        "LC_ALL": "en_US.UTF-8",
        "LANGUAGE": "",
        "LD_PRELOAD": str(args.probe.resolve()),
        "PLAINROOT_DESIGNER_MEASURE_SIZE": f"{width}x{height}",
    }
    environment.pop("PLAINROOT_DESIGNER_MEASURE_DISPLAY", None)
    if args.display:
        environment["PLAINROOT_DESIGNER_MEASURE_DISPLAY"] = "1"

    try:
        describe_run(args)
    except OSError as error:
        parser.exit(1, f"Could not read benchmark inputs: {error}\n")

    samples = []
    with TemporaryDirectory(prefix="plainroot-designer-edit-") as state:
        environment["XDG_STATE_HOME"] = state
        for index in range(6):
            label = "0 (warm-up)" if index == 0 else str(index)
            print("edit_sample", label, flush=True)
            try:
                sample = launch(command, environment, expected_size, args.display)
            except subprocess.TimeoutExpired as error:
                output = error.stdout
                if isinstance(output, bytes):
                    output = output.decode(errors="replace")
                if output:
                    print(output, end="", flush=True)
                parser.exit(1, f"Sample {index} timed out after {error.timeout} seconds\n")
            except (OSError, ValueError) as error:
                parser.exit(1, f"Sample {index} failed: {error}\n")
            if index:
                samples.append(sample)

    print("endpoint median min max")
    for endpoint in samples[0]:
        values = [sample[endpoint] for sample in samples]
        print(endpoint, *(f"{value:.3f}" for value in (median(values), min(values), max(values))))


if __name__ == "__main__":
    main()
