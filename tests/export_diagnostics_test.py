"""Check that unsupported export requests preserve both input and output."""

import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def reject(command, diagnostic):
    result = subprocess.run(command, capture_output=True, text=True, timeout=10,
                            env={**os.environ, "LC_ALL": "C", "LANGUAGE": ""})
    assert result.returncode == 1, result
    assert diagnostic in result.stderr, result.stderr


designer, fixture = map(Path, sys.argv[1:])
designer = designer.resolve()
with TemporaryDirectory(prefix="plainroot-designer-export-") as temporary:
    directory = Path(temporary)
    project = directory / "application.json"
    project.write_bytes(fixture.read_bytes())
    output = directory / "export.txt"
    output.write_text("existing export\n", encoding="utf-8")

    reject([designer, "--export-application-file", project, "application.rs", output],
           "The application project does not generate the requested file.")
    assert output.read_text(encoding="utf-8") == "existing export\n"
    assert project.read_bytes() == fixture.read_bytes()

    unsupported = json.loads(project.read_bytes())
    unsupported["views"][0]["document"]["nodes"][0]["kind"] = "page_carousel"
    project.write_text(json.dumps(unsupported), encoding="utf-8")
    encoded = project.read_bytes()
    bundle = directory / "generated"
    reject([designer, "--export-application", project, bundle],
           "Could not open a valid application project.")
    assert not bundle.exists()
    assert project.read_bytes() == encoded
