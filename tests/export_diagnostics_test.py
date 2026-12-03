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
    return result.stderr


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
    kind_error = "Widget 1 uses the unsupported type “page_carousel”. View “workspace”."
    for command in ("--export-application", "--regenerate-application", "--check-application-export"):
        result = reject([designer, command, project, bundle], kind_error)
        assert "Could not open a valid application project." in result
    reject([designer, "--export-application-file", project, "application.hpp", output], kind_error)
    assert not bundle.exists()
    assert project.read_bytes() == encoded
    assert output.read_text(encoding="utf-8") == "existing export\n"

    view = directory / "view.json"
    design = unsupported["views"][0]["document"]
    view.write_text(json.dumps(design), encoding="utf-8")
    reject([designer, "--export-lua", view, output], "Widget 1 uses the unsupported type “page_carousel”.")

    design["nodes"][0]["kind"] = "text_field"
    design["nodes"][0]["properties"]["future_mode"] = True
    view.write_text(json.dumps(design), encoding="utf-8")
    encoded = view.read_bytes()
    for command in ("--export-cpp", "--export-lua"):
        reject([designer, command, view, output], "Widget 1 has an invalid or unsupported “future_mode” field.")
        assert output.read_text(encoding="utf-8") == "existing export\n"
        assert view.read_bytes() == encoded
