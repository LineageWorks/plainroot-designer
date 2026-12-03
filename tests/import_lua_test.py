import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


DESIGNER = Path(sys.argv[1]).resolve()
SELECTION = Path(sys.argv[2]).resolve()
FIELD_VARIANTS = Path(sys.argv[3]).resolve()
CODE_BLOCK = Path(sys.argv[4]).resolve()
PROGRESS = Path(sys.argv[5]).resolve()
ATTACHMENTS = Path(sys.argv[6]).resolve()
ICON_ACTIONS = Path(sys.argv[7]).resolve()
FORM_FIELDS = Path(sys.argv[8]).resolve()
PAGING = Path(sys.argv[9]).resolve()
CHIPS = Path(sys.argv[10]).resolve()
DATE_TIME = Path(sys.argv[11]).resolve()
RICH_TEXT = Path(sys.argv[12]).resolve()
MEDIA = Path(sys.argv[13]).resolve()
LIST = Path(sys.argv[14]).resolve()
TABLE = Path(sys.argv[15]).resolve()
REPEAT = Path(sys.argv[16]).resolve()
DRAWER = Path(sys.argv[17]).resolve()
CHROME = Path(sys.argv[18]).resolve()
SOURCE = """
--[=[ An authored layout. ]=]
return {
  api_version = 1;
  root = {
    type = 'column', spacing = 8,
    children = {
      { type = 'label', text = 'Café', typography = 'title_small' },
      {
        type = 'button', style = 'text', action = 'draft.save',
        text = { message = 'Save', context = 'Save draft' },
      },
      { type = 'tab_bar', children = {} },
      { type = 'label', text = 'Invalid role', typography = 'custom' },
      { type = 'slot', id = 'details', flex = 1 },
    },
  },
};
""".encode()


def run(*arguments, expected=0):
    result = subprocess.run([DESIGNER, *arguments], capture_output=True, text=True, timeout=5)
    if result.returncode != expected:
        raise RuntimeError(result.stderr or f"Unexpected exit status {result.returncode}")
    return result.stderr


def test_import(temporary):
    project = temporary / "project"
    views = project / "views"
    views.mkdir(parents=True)
    source = views / "draft.ui.lua"
    source.write_bytes(SOURCE)
    output = temporary / "copy"
    run("--import-lua", project, "views/draft.ui.lua", output)

    design = json.loads((output / "view.json").read_bytes())
    status = json.loads((output / "import-report.json").read_bytes())
    entries = status["nodes"]
    assert status["source"] == "views/draft.ui.lua"
    assert [entry["status"] for entry in entries] == [
        "complete", "complete", "partial", "opaque", "opaque", "complete",
    ]
    issue = entries[2]["issues"][0]
    assert b"context = 'Save draft'" == SOURCE[issue["start_byte"]:issue["end_byte"]]
    opaque = entries[3]
    assert SOURCE[opaque["start_byte"]:opaque["end_byte"]].startswith(b"{ type = 'tab_bar'")
    assert opaque["issues"][0]["code"] == "unsupported_widget"
    assert len(opaque["fingerprint"]) == 16
    assert [entry["node_id"] for entry in entries] == [node["id"] for node in design["nodes"]]
    assert design["nodes"][1]["properties"] == {"typography": "title_small"}
    assert design["nodes"][2]["properties"] == {"style": "text"}
    assert design["nodes"][3]["label"] == "[tab_bar]"
    assert design["nodes"][5]["value"] == "details"
    run("--export-cpp", output / "view.json", temporary / "view.hpp")
    run("--export-lua", output / "view.json", temporary / "view.ui.lua")
    assert b"draft.save" in (temporary / "view.hpp").read_bytes()
    assert b'type = "slot", id = "details"' in (temporary / "view.ui.lua").read_bytes()
    assert {item.name for item in output.iterdir()} == {"view.json", "import-report.json"}
    repeated = temporary / "repeated"
    run("--import-lua", project, "views/draft.ui.lua", repeated, "--with-code")
    assert {item.name for item in repeated.iterdir()} == {
        "view.json", "import-report.json", "view.hpp", "view.ui.lua",
    }
    for name in ("view.json", "import-report.json"):
        assert (output / name).read_bytes() == (repeated / name).read_bytes()
    for name in ("view.hpp", "view.ui.lua"):
        code = (repeated / name).read_bytes()
        assert code == (temporary / name).read_bytes() and b"[tab_bar]" in code
    run("--import-lua", project, "views/draft.ui.lua", output, "--with-code", expected=1)
    assert {item.name for item in output.iterdir()} == {"view.json", "import-report.json"}
    assert source.read_bytes() == SOURCE


def test_rejected_sources(temporary):
    project = temporary / "scope"
    project.mkdir()
    outside = temporary / "outside.ui.lua"
    outside.write_bytes(SOURCE)
    (project / "alias.ui.lua").symlink_to(outside)
    os.mkfifo(project / "fifo.ui.lua")
    (project / "invalid-utf8.ui.lua").write_bytes(b"\xff")
    (project / "large.ui.lua").write_bytes(b" " * (256 * 1024 + 1))
    (project / "dynamic.ui.lua").write_text("return require('view')\n")
    (project / "broken.ui.lua").write_text("return { api_version = 1, root = {\n")
    (project / "duplicate.ui.lua").write_text("return { api_version = 1, api_version = 1 }\n")
    (project / "deep.ui.lua").write_text("return " + "{" * 28 + "}" * 28)
    (project / "dense.ui.lua").write_text("return {" + "0," * 4097 + "}")
    (project / "wrong-version.ui.lua").write_text("return { api_version = 2, root = { type = 'column' } }")
    output = temporary / "rejected"
    for path in (
        str(outside), "../outside.ui.lua", "alias.ui.lua", "fifo.ui.lua",
        "invalid-utf8.ui.lua", "large.ui.lua", "dynamic.ui.lua", "broken.ui.lua",
        "duplicate.ui.lua", "deep.ui.lua", "dense.ui.lua", "wrong-version.ui.lua", "missing.ui.lua",
    ):
        assert run("--import-lua", project, path, output, expected=1)
        assert not output.exists()
    assert outside.read_bytes() == SOURCE


def test_invalid_tab_contents(temporary):
    source = temporary / "tabs.ui.lua"
    source.write_text("""
return { api_version = 1, root = { type = 'column', children = {
  { type = 'tabs', children = { { type = 'label', text = 'Header' } } },
  { type = 'label', text = 'Footer' },
} } }
""")
    original = source.read_bytes()
    output = temporary / "tabs-copy"
    run("--import-lua", temporary, source.name, output)
    nodes = json.loads((output / "view.json").read_bytes())["nodes"]
    report = json.loads((output / "import-report.json").read_bytes())["nodes"]
    assert [node["label"] for node in nodes] == ["column", "[tabs]", "Footer"]
    assert report[1]["status"] == "opaque"
    assert report[1]["issues"][0]["code"] == "invalid_or_unrepresentable_properties"
    assert source.read_bytes() == original


def test_selection_controls(temporary):
    source = temporary / "selection.ui.lua"
    run("--export-lua", SELECTION, source)
    original = source.read_bytes()
    output = temporary / "selection-copy"
    run("--import-lua", temporary, source.name, output)
    nodes = json.loads((output / "view.json").read_bytes())["nodes"]
    report = json.loads((output / "import-report.json").read_bytes())["nodes"]
    assert len(nodes) == 4
    authored = json.loads(SELECTION.read_bytes())["nodes"]
    for expected, recovered in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "properties"):
            assert recovered[key] == expected[key], (key, recovered, expected)
    assert all(entry["status"] != "opaque" for entry in report)
    assert source.read_bytes() == original


def test_field_variants(temporary):
    source = temporary / "fields.ui.lua"
    run("--export-lua", FIELD_VARIANTS, source)
    synthetic = 'Q7qP'
    original = source.read_text().replace('type = "password_field",',
                                          f'type = "password_field", value = "{synthetic}",')
    assert synthetic in original
    source.write_text(original)
    output = temporary / "fields-copy"
    run("--import-lua", temporary, source.name, output)
    design = (output / "view.json").read_text()
    report = (output / "import-report.json").read_text()
    nodes = json.loads(design)["nodes"]
    assert len(nodes) == 3
    authored = json.loads(FIELD_VARIANTS.read_bytes())["nodes"]
    for expected, recovered in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "value", "action", "properties"):
            assert recovered[key] == expected[key], (key, recovered, expected)
    assert "password initial value" in report
    assert synthetic not in design and synthetic not in report
    assert source.read_text() == original


def test_code_block(temporary):
    source = temporary / "code.ui.lua"
    run("--export-lua", CODE_BLOCK, source)
    original = source.read_bytes()
    output = temporary / "code-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][-1]
    expected = json.loads(CODE_BLOCK.read_bytes())["nodes"][-1]
    for key in ("kind", "label", "value", "properties"):
        assert recovered[key] == expected[key], (key, recovered, expected)
    assert source.read_bytes() == original


def test_progress(temporary):
    source = temporary / "progress.ui.lua"
    run("--export-lua", PROGRESS, source)
    original = source.read_bytes()
    output = temporary / "progress-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][-2:]
    authored = json.loads(PROGRESS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_attachments(temporary):
    source = temporary / "attachments.ui.lua"
    run("--export-lua", ATTACHMENTS, source)
    original = source.read_bytes()
    output = temporary / "attachments-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(ATTACHMENTS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_icon_actions(temporary):
    source = temporary / "icon-actions.ui.lua"
    run("--export-lua", ICON_ACTIONS, source)
    original = source.read_bytes()
    output = temporary / "icon-actions-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(ICON_ACTIONS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_form_fields(temporary):
    source = temporary / "form-fields.ui.lua"
    run("--export-lua", FORM_FIELDS, source)
    original = source.read_bytes()
    output = temporary / "form-fields-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(FORM_FIELDS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked", "value"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


    mismatch = original.replace(b'binding = "value_2"', b'binding = "unmatched"', 1)
    assert mismatch != original
    invalid = temporary / "form-with-broken-binding.ui.lua"
    invalid.write_bytes(mismatch)
    output = temporary / "form-with-broken-binding-copy"
    run("--import-lua", temporary, invalid.name, output)
    report = json.loads((output / "import-report.json").read_bytes())["nodes"]
    assert report[1]["status"] == "opaque"
    assert invalid.read_bytes() == mismatch


def test_paging(temporary):
    source = temporary / "paging.ui.lua"
    run("--export-lua", PAGING, source)
    original = source.read_bytes()
    output = temporary / "paging-copy"
    run("--import-lua", temporary, source.name, output)
    nodes = json.loads((output / "view.json").read_bytes())["nodes"]
    expected = json.loads(PAGING.read_bytes())["nodes"]
    assert nodes[1]["kind"] == "pagination" and nodes[1]["label"] == "Results pages"
    assert nodes[1]["properties"] == expected[0]["properties"]
    assert nodes[2]["kind"] == "carousel" and nodes[2]["label"] == "Highlights"
    expected_carousel = dict(expected[1]["properties"], initial_page=nodes[5]["id"])
    assert nodes[2]["properties"] == expected_carousel
    assert nodes[5]["parent"] == nodes[2]["id"]
    assert source.read_bytes() == original


def test_chips(temporary):
    source = temporary / "chips.ui.lua"
    run("--export-lua", CHIPS, source)
    original = source.read_bytes()
    output = temporary / "chips-copy"
    run("--import-lua", temporary, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(CHIPS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_rich_text(project):
    source = project / "rich-text.ui.lua"
    run("--export-lua", RICH_TEXT, source)
    original = source.read_bytes()
    output = project / "rich-text-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(RICH_TEXT.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "value", "action"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original

    invalid = project / "duplicate-span.ui.lua"
    duplicate = original.replace(b'id = "support"', b'id = "topic"', 1)
    assert duplicate != original
    invalid.write_bytes(duplicate)
    output = project / "duplicate-span-copy"
    run("--import-lua", project, invalid.name, output)
    report = json.loads((output / "import-report.json").read_bytes())["nodes"]
    assert report[2]["status"] == "opaque"
    assert invalid.read_bytes() == duplicate


def test_media(project):
    source = project / "media.ui.lua"
    run("--export-lua", MEDIA, source)
    original = source.read_bytes()
    output = project / "media-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(MEDIA.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_list(project):
    source = project / "list.ui.lua"
    run("--export-lua", LIST, source)
    original = source.read_bytes()
    output = project / "list-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(LIST.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
        assert node["parent"] == expected["parent"] + 1
    assert source.read_bytes() == original

    invalid = project / "broken-list.ui.lua"
    invalid.write_text('return {api_version=1,root={type="list",children={{type="label",text="Orphan"}}}}\n')
    invalid_output = project / "broken-list-copy"
    run("--import-lua", project, invalid.name, invalid_output)
    repaired = json.loads((invalid_output / "view.json").read_bytes())["nodes"]
    assert [node["kind"] for node in repaired] == ["list", "list_item"]
    report = json.loads((invalid_output / "import-report.json").read_bytes())
    assert report["nodes"][-1]["status"] == "opaque"


def test_table(project):
    source = project / "table.ui.lua"
    run("--export-lua", TABLE, source)
    original = source.read_bytes()
    output = project / "table-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1]
    authored = json.loads(TABLE.read_bytes())["nodes"][0]
    for column in authored["properties"]["columns"]:
        column.pop("sample", None)
    for key in ("kind", "label", "properties"):
        assert recovered[key] == authored[key], (key, recovered, authored)
    assert b"Preview README.md" not in original
    assert source.read_bytes() == original


def test_repeat(project):
    source = project / "repeat.ui.lua"
    run("--export-lua", REPEAT, source)
    original = source.read_bytes()
    output = project / "repeat-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(REPEAT.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action"):
            assert node[key] == expected[key], (key, node, expected)
        assert node["parent"] == expected["parent"] + 1
    assert source.read_bytes() == original


def test_drawer(project):
    source = project / "navigation_drawer.ui.lua"
    run("--export-lua", DRAWER, source)
    original = source.read_bytes()
    output = project / "drawer-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"]
    authored = json.loads(DRAWER.read_bytes())["nodes"]
    assert [node for node in recovered if node["kind"] == "navigation_drawer"]
    for expected, node in zip((node for node in authored if node["kind"] == "navigation_drawer"),
                              (node for node in recovered if node["kind"] == "navigation_drawer"), strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_chrome(project):
    source = project / "chrome.ui.lua"
    run("--export-lua", CHROME, source)
    original = source.read_bytes()
    output = project / "chrome-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(CHROME.read_bytes())["nodes"]
    offset = recovered[0]["id"] - authored[0]["id"]
    for expected, node in zip(authored, recovered, strict=True):
        properties = expected["properties"].copy()
        if "leading_action" in properties:
            properties["leading_action"] += offset
        assert node["parent"] == expected["parent"] + offset
        assert node["properties"] == properties
        for key in ("kind", "label", "action"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


with TemporaryDirectory(prefix="plainroot-designer-import-") as directory:
    test_import(Path(directory))
    test_rejected_sources(Path(directory))
    test_invalid_tab_contents(Path(directory))
    test_selection_controls(Path(directory))
    test_field_variants(Path(directory))
    test_code_block(Path(directory))
    test_progress(Path(directory))
    test_attachments(Path(directory))
    test_icon_actions(Path(directory))
    test_form_fields(Path(directory))
    test_paging(Path(directory))
    test_chips(Path(directory))
    project = Path(directory)
    source = project / "date-time.ui.lua"
    run("--export-lua", DATE_TIME, source)
    original = source.read_bytes()
    output = project / "date-time-lua-copy"
    run("--import-lua", project, source.name, output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(DATE_TIME.read_bytes())["nodes"]
    for expected, node in zip(authored[2:], recovered[2:], strict=True):
        for key in ("kind", "label", "properties", "value"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original
    test_rich_text(project)
    test_media(project)
    test_list(project)
    test_table(project)
    test_repeat(project)
    test_drawer(project)
    test_chrome(project)
