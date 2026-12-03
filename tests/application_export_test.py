"""Verify guarded regeneration and the read-only check against real exports."""

import fcntl
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


designer, fixture, late_writer = map(Path, sys.argv[1:])
designer = designer.resolve()
environment = {**os.environ, "LC_ALL": "C", "LANGUAGE": ""}
history_name = ".plainroot-designer-export"


def run(command, project, output, *options, diagnostics=(), preload=None):
    session = environment.copy()
    if preload is not None:
        session["LD_PRELOAD"] = ":".join(filter(None, (session.get("LD_PRELOAD"), str(preload.resolve()))))
    result = subprocess.run([designer, command, project, output, *options], capture_output=True,
                            text=True, timeout=10, env=session)
    assert result.returncode == bool(diagnostics), result
    for diagnostic in diagnostics:
        assert diagnostic in result.stderr, result.stderr


def contents(directory):
    return {entry.name: ("link", os.readlink(entry)) if entry.is_symlink() else entry.read_bytes()
            for entry in directory.iterdir()}


with TemporaryDirectory(prefix="plainroot-designer-regeneration-") as temporary:
    parent = Path(temporary)
    project = parent / "application.json"
    latest = parent / "next.json"
    legacy = parent / "legacy"
    output = parent / "generated"
    project.write_bytes(fixture.read_bytes())
    revised = json.loads(project.read_bytes())
    revised["views"][0]["document"]["nodes"][0]["label"] = "Updated workspace caption"
    revised["views"].append({
        "id": "extra", "title": "Extra", "role": "page", "instances": [], "parameters": [],
        "document": {"version": 2, "next_id": 1, "root": {"kind": "column", "spacing": 12}, "nodes": []},
    })
    latest.write_text(json.dumps(revised), encoding="utf-8")
    original_design, updated_design = project.read_bytes(), latest.read_bytes()

    run("--export-application", project, legacy)
    run("--regenerate-application", project, output)
    expected = contents(legacy)
    clean = contents(output)
    assert {name: data for name, data in clean.items() if name != history_name} == expected
    sums = clean[history_name].decode().splitlines()
    assert sums[0] == "PLAINROOT-DESIGNER-EXPORT 1"
    assert sums[1:] == [f"{hashlib.sha256(data).hexdigest()}  {name}"
                        for name, data in sorted(expected.items())]

    run("--check-application-export", project, output)
    run("--check-application-export", latest, output,
        diagnostics=("Generated files differ.", "application.hpp differs from the expected file."))
    assert contents(output) == clean
    run("--regenerate-application", latest, output)
    run("--check-application-export", latest, output)
    refreshed = contents(output)
    assert refreshed["application.hpp"] != expected["application.hpp"]
    assert "view_extra.ui.lua" in refreshed and "view_extra.ui.lua" not in expected
    assert refreshed[history_name] != clean[history_name]
    inode = output.stat().st_ino
    run("--regenerate-application", latest, output)
    assert contents(output) == refreshed and output.stat().st_ino == inode
    run("--regenerate-application", project, output)
    assert contents(output) == clean
    run("--regenerate-application", latest, output)

    (output / "application.hpp").write_bytes(b"// Edit outside Designer\n")
    (output / "application.lua").unlink()
    (output / "untracked.txt").write_bytes(b"Keep these notes\n")
    conflicted = contents(output)
    run("--regenerate-application", project, output, diagnostics=(
        "Generated files differ.", "application.hpp differs from the expected file.",
        "application.lua is missing.", "untracked.txt is an unexpected entry."))
    assert contents(output) == conflicted
    (output / "untracked.txt").unlink()
    (output / "application.hpp").write_bytes(refreshed["application.hpp"])
    (output / "application.lua").symlink_to(project)
    linked = contents(output)
    run("--regenerate-application", project, output,
        diagnostics=("application.lua differs from the expected file.",))
    assert contents(output) == linked
    (output / "application.lua").unlink()
    (output / "application.lua").write_bytes(refreshed["application.lua"])

    (output / history_name).write_bytes(b"corrupt\n")
    corrupt_history = contents(output)
    run("--regenerate-application", latest, output,
        diagnostics=("The export history is unreadable or invalid.",))
    assert contents(output) == corrupt_history
    (output / history_name).write_bytes(refreshed[history_name])

    parent_fd = os.open(parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(parent_fd, fcntl.LOCK_EX)
        run("--regenerate-application", project, output,
            diagnostics=("Could not access the export folder.",))
        assert contents(output) == refreshed
    finally:
        os.close(parent_fd)

    run("--regenerate-application", project, output, preload=late_writer,
        diagnostics=("application.hpp differs from the expected file.",))
    assert contents(output) == {**refreshed, "application.hpp": b"// edited during export\n"}

    run("--regenerate-application", latest, legacy,
        diagnostics=("This folder has no matching export history.",))
    assert contents(legacy) == expected
    run("--regenerate-application", project, legacy)
    assert contents(legacy) == clean
    (legacy / "messages.pot").unlink()
    run("--check-application-export", project, legacy, diagnostics=("messages.pot is missing.",))
    run("--check-application-export", project, legacy, "--without-messages")
    assert not (legacy / "messages.pot").exists()
    assert not list(parent.glob(".plainroot-designer-*"))
    assert project.read_bytes() == original_design and latest.read_bytes() == updated_design
