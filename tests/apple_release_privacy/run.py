"""Exercise the public Apple bundle privacy gate without a real app or credentials."""
from pathlib import Path
import plistlib
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(dir=root / "build", prefix="privacy-check-") as temp:
    app = Path(temp)
    base = {
        "CFBundleDisplayName": "Ship of Harkinian", "CFBundleName": "Ship of Harkinian",
        "CFBundleIdentifier": "com.shipofharkinian.ios", "CFBundleExecutable": "Ship of Harkinian",
        "SOHCloudKitProvisionedBuild": False,
    }

    def check(info, rejected=False, binary=b"public app"):
        (app / "Info.plist").write_bytes(plistlib.dumps(info))
        with patch.object(sys, "argv", ["verify", str(app)]), \
             patch("subprocess.run", return_value=subprocess.CompletedProcess([], 1, b"", b"code object is not signed at all")), \
             patch("subprocess.check_output", return_value=binary):
            try:
                runpy.run_path(str(root / "scripts/verify-apple-release-privacy.py"))
            except AssertionError:
                assert rejected, "Unexpected privacy failure"
            else:
                assert not rejected, "Privacy gate accepted private data"

    check(base)
    for key, value in [("DevelopmentTeam", "EXAMPLE"), ("Contact", "person@example.invalid"),
                       ("Path", "/Users/example/project"), ("TVOSSettingsProfile", {}),
                       ("CFBundleDisplayName", "Private title")]:
        check({**base, key: value}, rejected=True)
    for name in ["embedded.mobileprovision", "certificate.p12", "shipofharkinian.json"]:
        file = app / name
        file.touch()
        check(base, rejected=True)
        file.unlink()
    check(base, rejected=True, binary=b"/Users/example/source.cpp")
print("PASS: privacy gate rejects personal metadata, signing files, settings, and local paths.")
