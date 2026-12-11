"""Preprocess the actual Stats label block for every supported platform.

No ROM, SDK, device, or generated game assets are required.
"""
import argparse
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "soh/soh/Enhancements/debugger/SohStatsWindow.cpp"
CASES = [
    ("Android", ["__ANDROID__", "__linux__"]),
    ("Android", ["__ANDROID__"]),
    ("tvOS", ["__TVOS__", "__IOS__", "__APPLE__"]),
    ("tvOS", ["__TVOS__", "__APPLE__"]),
    ("iOS", ["__IOS__", "__APPLE__"]),
    ("iOS", ["__IOS__", "__APPLE__", "TARGET_OS_SIMULATOR=1"]),
    ("tvOS", ["__TVOS__", "__IOS__", "__APPLE__", "TARGET_OS_SIMULATOR=1"]),
    ("Windows", ["_WIN32"]),
    ("macOS", ["__APPLE__"]),
    ("Linux", ["__linux__"]),
    ("Unknown", []),
]


def check(source, compiler):
    match = re.search(r"^#if[^\n]*\n(?:(?!^#endif).)*Platform:.*?^#endif", source, re.M | re.S)
    if not match:
        raise AssertionError("Stats platform block missing; update the test for the new implementation")
    for expected, defines in CASES:
        result = subprocess.run(
            [compiler, "-E", "-P", "-x", "c++", "-undef", *["-D" + d for d in defines], "-"],
            input=match.group(), text=True, capture_output=True, check=True,
        )
        labels = re.findall(r'ImGui::Text\("Platform: ([^"]+)"\)', result.stdout)
        assert labels == [expected], f"{defines}: expected {expected}, got {labels}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default="c++")
    args = parser.parse_args()
    production = SOURCE.read_text()
    check(production, args.compiler)
    # Prove the overlap cases catch the original regression, not just happy paths.
    for label in ("Android", "tvOS"):
        broken = production.replace(f'ImGui::Text("Platform: {label}")', 'ImGui::Text("Platform: Wrong")')
        try:
            check(broken, args.compiler)
        except AssertionError:
            pass
        else:
            raise AssertionError(f"Test failed to detect a broken {label} label")
    print("PASS: 11 platform cases, mobile/desktop overlaps, Apple simulators, and negative controls")
