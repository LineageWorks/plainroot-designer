import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


DESIGNER = Path(sys.argv[1]).resolve()
MODE = sys.argv[2]
SETTINGS = Path(sys.argv[3]).resolve()
CONTENT = Path(sys.argv[4]).resolve()
SHELL_LAYOUT = Path(sys.argv[5]).resolve()
TABS = Path(sys.argv[6]).resolve()
SWITCHER = Path(sys.argv[7]).resolve()
DISCLOSURE = Path(sys.argv[8]).resolve()
SELECTION = Path(sys.argv[9]).resolve()
FIELD_VARIANTS = Path(sys.argv[10]).resolve()
CODE_BLOCK = Path(sys.argv[11]).resolve()
PROGRESS = Path(sys.argv[12]).resolve()
ATTACHMENTS = Path(sys.argv[13]).resolve()
ICON_ACTIONS = Path(sys.argv[14]).resolve()
FORM_FIELDS = Path(sys.argv[15]).resolve()
PAGING = Path(sys.argv[16]).resolve()
CHIPS = Path(sys.argv[17]).resolve()
DATE_TIME = Path(sys.argv[18]).resolve()
RICH_TEXT = Path(sys.argv[19]).resolve()
MEDIA = Path(sys.argv[20]).resolve()
LIST = Path(sys.argv[21]).resolve()
TABLE = Path(sys.argv[22]).resolve()
REPEAT = Path(sys.argv[23]).resolve()
DRAWER = Path(sys.argv[24]).resolve()
CHROME = Path(sys.argv[25]).resolve()
VIEW = """
#include "absent-header.hpp"
bool add_child(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return parent != nullptr && child != nullptr &&
         plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK;
}
plainroot_ui_widget* settings(plainroot_ui_context* context, bool show_help) {
  auto* root = plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
  auto* heading = plainroot_ui_label_create_v1(context, "Café", 5, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 100);
  if (plainroot_ui_label_set_typography_v1(heading, PLAINROOT_UI_LABEL_TITLE_SMALL) != PLAINROOT_UI_RESULT_OK ||
      !add_child(root, heading)) return nullptr;
  auto* apply = plainroot_ui_button_create_v1(context, "Apply", 5, 0, handle_apply, context);
  plainroot_ui_button_set_style_v1(apply, PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  plainroot_ui_widget_add_child_v1(root, apply);
  if (show_help) {
    add_child(root, plainroot_ui_card_create_v1(context, PLAINROOT_UI_CARD_ELEVATED, 0));
  }
  for (auto item : items) {
    add_child(root, make_item(context, item));
  }
  add_child(root, make_footer(context));
  add_child(root, external_widget);
  return root;
}
"""


def run(*arguments, expected=0):
    result = subprocess.run([DESIGNER, *arguments], capture_output=True, text=True, timeout=10)
    if result.returncode != expected:
        raise RuntimeError(result.stderr or f"Unexpected exit status {result.returncode}")
    return result.stderr


def bundle(path):
    return (
        json.loads((path / "view.json").read_bytes())["nodes"],
        json.loads((path / "import-report.json").read_bytes()),
    )


def test_handwritten(project):
    source = project / "draft.cpp"
    source.write_text(VIEW)
    original = source.read_bytes()
    output = project / "copy"
    run("--import-cpp", project, source.name, output)
    nodes, report = bundle(output)
    assert [node["kind"] for node in nodes] == [
        "column", "label", "button", "label", "label", "label", "label",
    ]
    assert nodes[0]["properties"] == {"spacing": 8}
    assert nodes[1]["label"] == "Café"
    assert nodes[1]["properties"] == {"typography": "title_small", "flex": 100}
    assert nodes[2]["label"] == "Apply" and nodes[2]["action"] == "handle_apply"
    assert nodes[2]["properties"] == {"style": "outlined"}
    assert [entry["status"] for entry in report["nodes"]] == [
        "complete", "complete", "partial", "opaque", "opaque", "opaque", "opaque",
    ]
    opaque = report["nodes"][3:]
    assert [entry["issues"][0]["code"] for entry in opaque] == [
        "unresolved_cpp_reference", "unresolved_cpp_reference",
        "dynamic_cpp_construction", "dynamic_cpp_construction",
    ]
    assert original[opaque[0]["start_byte"]:opaque[0]["end_byte"]] == b"make_footer(context)"
    assert original[opaque[2]["start_byte"]:opaque[2]["end_byte"]].startswith(b"if (show_help)")
    run("--export-cpp", output / "view.json", project / "copy.hpp")
    run("--export-lua", output / "view.json", project / "copy.ui.lua")
    assert b"PLAINROOT_UI_COLOR_ON_SURFACE_V3, 100.0F" in (project / "copy.hpp").read_bytes()
    assert b'flex = 100' in (project / "copy.ui.lua").read_bytes()
    code = project / "handwritten-with-code"
    run("--import-cpp", project, source.name, code, "--with-code")
    assert bundle(code) == (nodes, report)
    assert (code / "view.hpp").read_bytes() == (project / "copy.hpp").read_bytes()
    assert (code / "view.ui.lua").read_bytes() == (project / "copy.ui.lua").read_bytes()
    run("--import-cpp", project, source.name, output, expected=1)
    assert source.read_bytes() == original


def test_selection(project):
    source = project / "multiple.cpp"
    source.write_text(VIEW + """
plainroot_ui_widget* other(plainroot_ui_context* context) {
  return plainroot_ui_label_create_v1(context, "Other", 5, PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0);
}
""")
    output = project / "selected"
    assert "Multiple C++ views" in run("--import-cpp", project, source.name, output, expected=1)
    assert "No supported C++ view" in run("--import-cpp", project, source.name, "missing", output, expected=1)
    assert not output.exists()
    run("--import-cpp", project, source.name, "other", output, "--with-code")
    nodes, _ = bundle(output)
    assert len(nodes) == 1 and nodes[0]["label"] == "Other"
    assert b"Other" in (output / "view.hpp").read_bytes()
    broken = project / "broken.hpp"
    broken.write_text("plainroot_ui_widget* create( {")
    assert "could not be parsed" in run("--import-cpp", project, broken.name, project / "broken", expected=1)
    assert not (project / "broken").exists()
    alias = project / "alias.cpp"
    alias.symlink_to(source)
    assert "inside the selected project" in run("--import-cpp", project, alias.name, output, expected=1)


def test_generated(project):
    source = project / "generated.hpp"
    run("--export-cpp", SETTINGS, source)
    previous = source.read_bytes()
    output = project / "generated"
    run("--import-cpp", project, source.name, output)
    nodes, report = bundle(output)
    assert [(node["kind"], node["label"]) for node in nodes if node["kind"] != "column"] == [
        ("label", "Appearance"), ("label", "Display name"), ("text_field", "Display name"),
        ("switch", "Dark theme"), ("button", "Apply"), ("label", "Help"), ("slot", "markdown_5"),
    ]
    apply = next(node for node in nodes if node["kind"] == "button")
    assert apply["action"] == "form.apply"
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == previous


def test_feedback_content(project):
    source = project / "feedback.hpp"
    run("--export-cpp", CONTENT, source)
    previous = source.read_bytes()
    output = project / "feedback"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    dividers = [node["properties"]["orientation"] for node in nodes if node["kind"] == "divider"]
    assert sorted(dividers) == ["horizontal", "vertical"]
    callouts = [node for node in nodes if node["kind"] == "callout"]
    assert sorted(node["properties"]["tone"] for node in callouts) == ["error", "info", "success", "warning"]
    warning = next(node for node in callouts if node["properties"]["tone"] == "warning")
    paragraph = next(node for node in nodes if node["parent"] == warning["id"])
    assert paragraph["kind"] == "paragraph" and paragraph["value"].startswith("A compact workspace")
    position = nodes.index(paragraph)
    recovered = report["nodes"][position]
    assert recovered["status"] == "partial"
    assert all(issue["code"] == "unmapped_text_metadata" for issue in recovered["issues"])
    assert source.read_bytes() == previous


def test_shell_layout(project):
    source = project / "shell.hpp"
    run("--export-cpp", SHELL_LAYOUT, source)
    original = source.read_bytes()
    output = project / "shell"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    by_label = {node["label"]: node for node in nodes}
    assert by_label["Project commands"]["properties"] == {"last_item": "end"}
    assert by_label["Project split"]["properties"] == {
        "first_percent": 40, "first_minimum": 160, "second_minimum": 160,
        "divider_size": 10, "flex": 1,
    }
    assert by_label["Output split"]["properties"]["axis"] == "vertical"
    draft = by_label["Unfinished split"]["id"]
    assert [node["kind"] for node in nodes if node["parent"] == draft] == ["label", "column"]
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_tabs(project):
    source = project / "tabs.hpp"
    run("--export-cpp", TABS, source)
    original = source.read_bytes()
    output = project / "tabs"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    group = next(node for node in nodes if node["kind"] == "tabs")
    pages = [node for node in nodes if node["parent"] == group["id"]]
    assert group["label"] == "Document tabs"
    assert [page["label"] for page in pages] == ["Overview", "Editor", "Output"]
    assert group["properties"]["initial_tab"] == pages[1]["id"]
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_switcher(project):
    source = project / "switcher.hpp"
    run("--export-cpp", SWITCHER, source)
    original = source.read_bytes()
    output = project / "switcher"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    by_label = {node["label"]: node for node in nodes}
    assert by_label["Workspace pages"]["properties"] == {
        "initial_page": by_label["Inspect"]["id"], "page_binding": "workspace_mode",
        "transition": "crossfade", "flex": 1,
    }
    assert by_label["Status pages"]["properties"]["page_binding"] == "page_4"
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_disclosure(project):
    source = project / "disclosure.hpp"
    run("--export-cpp", DISCLOSURE, source)
    original = source.read_bytes()
    output = project / "disclosure"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    by_label = {node["label"]: node for node in nodes}
    advanced = by_label["Advanced"]
    header = by_label["Reset"]
    assert advanced["properties"] == {"header_action": header["id"]}
    assert header["parent"] == advanced["id"] and header["action"] == "draft.reset"
    assert header["properties"] == {"style": "text"}
    assert by_label["More options"]["properties"] == {"expanded": True}
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_selection_controls(project):
    source = project / "selection.hpp"
    run("--export-cpp", SELECTION, source)
    original = source.read_bytes()
    output = project / "selection"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    assert len(nodes) == 4
    authored = json.loads(SELECTION.read_bytes())["nodes"]
    for expected, recovered in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "properties"):
            assert recovered[key] == expected[key], (key, recovered, expected)
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_field_variants(project):
    source = project / "fields.hpp"
    run("--export-cpp", FIELD_VARIANTS, source)
    synthetic = 'Q7qP'
    original = source.read_text().replace('constexpr std::string_view initial = "";',
                                          f'constexpr std::string_view initial = "{synthetic}";')
    assert synthetic in original
    source.write_text(original)
    output = project / "fields"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    assert len(nodes) == 3
    authored = json.loads(FIELD_VARIANTS.read_bytes())["nodes"]
    for expected, recovered in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "value", "action", "properties"):
            assert recovered[key] == expected[key], (key, recovered, expected)
    assert any(issue.get("field") == "password initial value"
               for issue in report["nodes"][2]["issues"])
    assert synthetic not in (output / "view.json").read_text()
    assert synthetic not in (output / "import-report.json").read_text()
    assert source.read_text() == original


def test_code_block(project):
    source = project / "code.hpp"
    run("--export-cpp", CODE_BLOCK, source)
    original = source.read_bytes()
    output = project / "code-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    expected = json.loads(CODE_BLOCK.read_bytes())["nodes"][-1]
    for key in ("kind", "label", "value", "properties"):
        assert nodes[-1][key] == expected[key], (key, nodes[-1], expected)
    assert report["nodes"][-1]["status"] != "opaque"
    assert source.read_bytes() == original


def test_progress(project):
    source = project / "progress.hpp"
    run("--export-cpp", PROGRESS, source)
    original = source.read_bytes()
    output = project / "progress-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    authored = json.loads(PROGRESS.read_bytes())["nodes"]
    for expected, node in zip(authored, nodes[-2:], strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_attachments(project):
    source = project / "attachments.hpp"
    run("--export-cpp", ATTACHMENTS, source)
    original = source.read_bytes()
    output = project / "attachments-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    authored = json.loads(ATTACHMENTS.read_bytes())["nodes"]
    for expected, node in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_icon_actions(project):
    source = project / "icon-actions.hpp"
    run("--export-cpp", ICON_ACTIONS, source)
    original = source.read_bytes()
    output = project / "icon-actions-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    authored = json.loads(ICON_ACTIONS.read_bytes())["nodes"]
    for expected, node in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


def test_form_fields(project):
    source = project / "form-fields.hpp"
    run("--export-cpp", FORM_FIELDS, source)
    original = source.read_bytes()
    output = project / "form-fields-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes, report = bundle(output)
    authored = json.loads(FORM_FIELDS.read_bytes())["nodes"]
    for expected, node in zip(authored, nodes[1:], strict=True):
        for key in ("kind", "label", "properties", "action", "checked", "value"):
            assert node[key] == expected[key], (key, node, expected)
    assert all(entry["status"] != "opaque" for entry in report["nodes"])
    assert source.read_bytes() == original


    mismatch = original.replace(b"append(field, form_1)", b"append(nullptr, form_1)", 1)
    assert mismatch != original
    invalid = project / "form-without-input.hpp"
    invalid.write_bytes(mismatch)
    output = project / "form-without-input-copy"
    run("--import-cpp", project, invalid.name, "create", output)
    _, report = bundle(output)
    assert report["nodes"][1]["status"] == "opaque"
    assert invalid.read_bytes() == mismatch


def test_paging(project):
    source = project / "paging.hpp"
    run("--export-cpp", PAGING, source)
    original = source.read_bytes()
    output = project / "paging-copy"
    run("--import-cpp", project, source.name, "create", output)
    nodes = json.loads((output / "view.json").read_bytes())["nodes"]
    expected = json.loads(PAGING.read_bytes())["nodes"]
    assert nodes[1]["kind"] == "pagination" and nodes[1]["label"] == "Results pages"
    assert nodes[1]["properties"] == expected[0]["properties"]
    assert nodes[2]["kind"] == "carousel" and nodes[2]["label"] == "Highlights"
    expected_carousel = dict(expected[1]["properties"], initial_page=nodes[5]["id"])
    assert nodes[2]["properties"] == expected_carousel
    assert nodes[5]["parent"] == nodes[2]["id"]
    assert source.read_bytes() == original


def test_chips(project):
    source = project / "chips.hpp"
    run("--export-cpp", CHIPS, source)
    original = source.read_bytes()
    output = project / "chips-copy"
    run("--import-cpp", project, source.name, "create", output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(CHIPS.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_rich_text(project):
    source = project / "rich-text.hpp"
    run("--export-cpp", RICH_TEXT, source)
    original = source.read_bytes()
    output = project / "rich-text-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(RICH_TEXT.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "value", "action"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_media(project):
    source = project / "media.hpp"
    run("--export-cpp", MEDIA, source)
    original = source.read_bytes()
    output = project / "media-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(MEDIA.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties"):
            assert node[key] == expected[key], (key, node, expected)
    assert source.read_bytes() == original


def test_list(project):
    source = project / "list.hpp"
    run("--export-cpp", LIST, source)
    original = source.read_bytes()
    output = project / "list-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1:]
    authored = json.loads(LIST.read_bytes())["nodes"]
    for expected, node in zip(authored, recovered, strict=True):
        for key in ("kind", "label", "properties", "action", "checked"):
            assert node[key] == expected[key], (key, node, expected)
        assert node["parent"] == expected["parent"] + 1
    assert source.read_bytes() == original


def test_table(project):
    source = project / "table.hpp"
    run("--export-cpp", TABLE, source)
    original = source.read_bytes()
    output = project / "table-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    recovered = json.loads((output / "view.json").read_bytes())["nodes"][1]
    authored = json.loads(TABLE.read_bytes())["nodes"][0]
    for column in authored["properties"]["columns"]:
        column.pop("sample", None)
    for key in ("kind", "label", "properties"):
        assert recovered[key] == authored[key], (key, recovered, authored)
    assert b"Preview README.md" not in original
    assert source.read_bytes() == original


def test_repeat(project):
    source = project / "repeat.hpp"
    run("--export-cpp", REPEAT, source)
    original = source.read_bytes()
    output = project / "repeat-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    document = json.loads((output / "view.json").read_bytes())
    assert [node["label"] for node in document["nodes"]] == ["column", "[repeat]", "After list"]
    report = json.loads((output / "import-report.json").read_bytes())
    assert report["nodes"][1]["status"] == "opaque"
    assert source.read_bytes() == original


def test_drawer(project):
    source = project / "navigation_drawer.hpp"
    run("--export-cpp", DRAWER, source)
    original = source.read_bytes()
    output = project / "drawer-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    document = json.loads((output / "view.json").read_bytes())
    assert [node["label"] for node in document["nodes"] if node["label"] in {"[navigation_drawer]", "Content", "Pane"}] == [
        "[navigation_drawer]", "Content", "[navigation_drawer]", "Pane"
    ]
    report = json.loads((output / "import-report.json").read_bytes())
    assert [node["status"] for node in report["nodes"]].count("opaque") == 2
    assert source.read_bytes() == original


def test_chrome(project):
    source = project / "chrome.hpp"
    run("--export-cpp", CHROME, source)
    original = source.read_bytes()
    output = project / "chrome-cpp-copy"
    run("--import-cpp", project, source.name, "create", output)
    document = json.loads((output / "view.json").read_bytes())
    labels = [node["label"] for node in document["nodes"]]
    assert labels.count("[app_bar]") == 1 and labels.count("[menu_button]") == 2, labels
    report = json.loads((output / "import-report.json").read_bytes())
    assert sum(node["status"] == "opaque" for node in report["nodes"]) >= 3
    assert source.read_bytes() == original


with TemporaryDirectory(prefix="plainroot-designer-cpp-import-") as directory:
    project = Path(directory)
    if MODE == "enabled":
        test_handwritten(project)
        test_selection(project)
        test_generated(project)
        test_feedback_content(project)
        test_shell_layout(project)
        test_tabs(project)
        test_switcher(project)
        test_disclosure(project)
        test_selection_controls(project)
        test_field_variants(project)
        test_code_block(project)
        test_progress(project)
        test_attachments(project)
        test_icon_actions(project)
        test_form_fields(project)
        test_paging(project)
        test_chips(project)
        source = project / "date-time.hpp"
        run("--export-cpp", DATE_TIME, source)
        original = source.read_bytes()
        output = project / "date-time-cpp-copy"
        run("--import-cpp", project, source.name, "create", output)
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
    else:
        output = project / "copy"
        assert "requires Tree-sitter" in run("--import-cpp", project, "example.cpp", output, expected=1)
        assert not output.exists()
