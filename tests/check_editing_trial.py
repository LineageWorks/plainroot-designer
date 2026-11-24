"""Check the saved design and exports from a first-time editing trial."""

import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


def check_design(path, caption):
    fixture = Path(__file__).with_name("settings.json")
    original = json.loads(fixture.read_bytes())
    expected = [dict(node, parent=0, properties={}) for node in original["nodes"]]
    original_ids = {node["id"] for node in expected}
    saved = json.loads(path.read_bytes())
    if saved["version"] == original["version"]:
        raise ValueError("The design is still in the original fixture format. Save the edited design in Designer.")
    if saved["root"] != {"kind": "column", "spacing": 12}:
        raise ValueError("The saved form changed the original root layout.")
    if [node for node in saved["nodes"] if node["id"] in original_ids] != expected:
        raise ValueError("The original widgets changed.")

    added = [node for node in saved["nodes"] if node["id"] not in original_ids]
    if len(added) != 1:
        raise ValueError("The saved form must contain exactly one added widget.")
    expected_label = {
        "id": added[0]["id"],
        "kind": "label",
        "label": caption,
        "value": "",
        "action": "",
        "checked": False,
        "parent": 0,
        "properties": {},
    }
    if added[0] != expected_label:
        raise ValueError("The added widget is not a label with its initial properties restored.")


def check_exports(designer, design, cpp, lua):
    with TemporaryDirectory(prefix="plainroot-designer-editing-trial-") as temporary:
        for option, actual in (("--export-cpp", cpp), ("--export-lua", lua)):
            expected = Path(temporary) / actual.name
            subprocess.run([designer, option, design, expected], check=True)
            if actual.read_bytes() != expected.read_bytes():
                raise ValueError(f"{actual} differs from a fresh export of the saved design.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("designer", help="Installed Designer used in the trial")
    parser.add_argument("design", type=Path, help="Participant's saved settings design")
    parser.add_argument("cpp", type=Path, help="Participant's C++ export")
    parser.add_argument("lua", type=Path, help="Participant's Lua export")
    parser.add_argument("--label", default="Label", help="Palette label in the trial language")
    args = parser.parse_args()
    try:
        check_design(args.design, args.label)
        check_exports(args.designer, args.design, args.cpp, args.lua)
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
    print("The saved design and both exports match the editing task.")


if __name__ == "__main__":
    main()
