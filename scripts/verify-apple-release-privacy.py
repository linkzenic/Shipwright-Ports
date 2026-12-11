"""Fail closed on private metadata in an unsigned public Apple app bundle."""
import pathlib
import plistlib
import re
import subprocess
import sys

app = pathlib.Path(sys.argv[1])
info = plistlib.loads((app / "Info.plist").read_bytes())
assert info["CFBundleDisplayName"] == "Ship of Harkinian", "Nonstandard display name"
assert info["CFBundleName"] == "Ship of Harkinian", "Nonstandard bundle name"
assert info["CFBundleIdentifier"] in {"com.shipofharkinian.ios", "com.shipofharkinian.tvos"}
assert info.get("SOHCloudKitProvisionedBuild") is False, "Public build must not claim personal provisioning"

private_keys = {
    "application-identifier", "com.apple.developer.team-identifier",
    "com.apple.developer.icloud-container-identifiers", "keychain-access-groups",
    "DevelopmentTeam", "TeamIdentifier", "ProvisioningProfile", "ProvisioningProfileUUID",
}
email = re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}")
user_path = re.compile(r"(?:/Users/|/home/|[A-Za-z]:\\Users\\)")

def check_metadata(value):
    if isinstance(value, dict):
        for key, item in value.items():
            assert key not in private_keys and not key.startswith("TVOS"), "Private metadata key"
            check_metadata(item)
    elif isinstance(value, (list, tuple)):
        for item in value:
            check_metadata(item)
    elif isinstance(value, str):
        assert not email.search(value), "Email address in bundle metadata"
        assert not user_path.search(value), "Local user path in bundle metadata"

for path in app.rglob("*"):
    assert not path.is_symlink(), "Unexpected symlink in public app"
    assert path.name not in {
        "embedded.mobileprovision", "_CodeSignature", "BundledMods", "InitialData",
        "MacSettingsProfile.json", "Save", "shipofharkinian.json",
    }, "Private file in public app"
    assert path.suffix.lower() not in {".mobileprovision", ".p12", ".pfx", ".cer", ".key", ".entitlements"}, "Signing material in public app"
    if path.is_file() and path.suffix == ".plist":
        check_metadata(plistlib.loads(path.read_bytes()))

result = subprocess.run(["codesign", "-d", str(app)], capture_output=True)
assert result.returncode != 0 and b"not signed at all" in result.stderr, "Public app must have no code signature"
executable = app / info["CFBundleExecutable"]
strings = subprocess.check_output(["strings", str(executable)]).decode("utf-8", "replace")
assert not user_path.search(strings), "Local user path in executable"
print("PASS: standard identity; no provisioning, signing material, private bundle metadata, metadata emails, or local user paths.")
