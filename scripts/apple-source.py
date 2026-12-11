"""Generate the public iOS catalog from a verified, published release IPA."""
import argparse
import hashlib
import json
import pathlib
import plistlib
import re
import shutil
import zipfile

REPO = "linkzenic/Shipwright-Ports"
SITE = "https://linkzenic.github.io/Shipwright-Ports"
BUNDLE = "com.shipofharkinian.ios"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def make_source(release, ipa):
    require(not release.get("draft", True) and not release.get("prerelease", True),
            "Only published stable releases can enter the source")
    tag = release["tag_name"]
    require(re.fullmatch(r"v\d+\.\d+\.\d+-ports\.\d+", tag), "Unexpected release tag")
    require(release["html_url"] == f"https://github.com/{REPO}/releases/tag/{tag}", "Wrong repository")
    name = f"Ship-of-Harkinian-{tag[1:]}-iOS-unsigned.ipa"
    assets = [a for a in release["assets"] if a["name"] == name]
    require(len(assets) == 1, "Expected exactly one standard iOS IPA")
    asset = assets[0]
    url = f"https://github.com/{REPO}/releases/download/{tag}/{name}"
    require(asset["browser_download_url"] == url and asset["state"] == "uploaded", "Invalid asset")
    require(ipa.stat().st_size == asset["size"] > 0, "Asset size mismatch")
    digest = hashlib.sha256(ipa.read_bytes()).hexdigest()
    require(asset.get("digest") == f"sha256:{digest}", "Asset checksum missing or mismatched")
    with zipfile.ZipFile(ipa) as archive:
        names = archive.namelist()
        require(len(names) == len(set(names)), "Duplicate archive entries")
        private_names = {"embedded.mobileprovision", "_CodeSignature", "BundledMods", "InitialData",
                         "MacSettingsProfile.json", "Save", "shipofharkinian.json"}
        for name in names:
            path = pathlib.PurePosixPath(name)
            require(not path.is_absolute() and ".." not in path.parts, "Unsafe archive path")
            require(not private_names.intersection(path.parts), "Private files in public IPA")
            require(path.suffix.lower() not in {".mobileprovision", ".p12", ".pfx", ".cer", ".key",
                                               ".entitlements", ".z64", ".n64", ".v64", ".otr"},
                    "Signing material or game assets in public IPA")
            require(path.suffix.lower() != ".o2r" or path.name == "soh.o2r", "Game archive in IPA")
        roots = [n for n in names if re.fullmatch(r"Payload/[^/]+\.app/Info.plist", n)]
        require(roots == ["Payload/Ship of Harkinian.app/Info.plist"], "Unexpected application bundle")
        require(not any(".appex/" in n for n in names), "Extensions require a permissions audit")
        info = plistlib.loads(archive.read(roots[0]))
    require(info["CFBundleIdentifier"] == BUNDLE, "Wrong bundle identifier")
    require(info["CFBundleName"] == info["CFBundleDisplayName"] == "Ship of Harkinian", "Nonstandard branding")
    require(info.get("SOHCloudKitProvisionedBuild") is False, "Private cloud provisioning")
    require(info.get("CFBundleSupportedPlatforms") == ["iPhoneOS"], "Not an iOS device build")
    require(info["CFBundleShortVersionString"] == tag[1:].split("-ports.")[0], "Version mismatch")
    require(re.fullmatch(r"\d+(?:\.\d+)*", str(info["CFBundleVersion"])), "Invalid build number")
    require(re.fullmatch(r"\d+(?:\.\d+)*", info["MinimumOSVersion"]), "Invalid minimum OS")
    privacy = {k: v for k, v in info.items() if k.startswith("NS") and "UsageDescription" in k}
    require(all(isinstance(v, str) and v.strip() for v in privacy.values()), "Invalid privacy descriptions")
    require(not re.search(r"(?:/Users/|/home/|[\w.+-]+@[\w.-]+\.[A-Za-z]{2,})", json.dumps(privacy)),
            "Private information in permission descriptions")
    version = {
        "version": info["CFBundleShortVersionString"], "buildVersion": str(info["CFBundleVersion"]),
        "marketingVersion": tag[1:], "date": release["published_at"], "downloadURL": url,
        "size": asset["size"], "sha256": digest, "minOSVersion": info["MinimumOSVersion"],
        "localizedDescription": f"Release notes: {release['html_url']}",
    }
    return {
        "name": "Linkzenic — Ship of Harkinian", "identifier": "com.linkzenic.shipwright.source",
        "sourceURL": f"{SITE}/source.json", "website": SITE, "iconURL": f"{SITE}/icon.png",
        "subtitle": "Ship of Harkinian for iPhone and iPad",
        "apps": [{
            "name": "Ship of Harkinian", "bundleIdentifier": BUNDLE,
            "developerName": "Linkzenic / Harbour Masters", "iconURL": f"{SITE}/icon.png",
            "category": "games",
            "localizedDescription": "Linkzenic's iOS port of Harbour Masters' Ship of Harkinian. "
                "Includes touch layouts and controller support. Requires a compatible, legally sourced "
                "ROM supplied by the user; no game data is included. This unsigned public build does "
                "not enable developer-provisioned iCloud or CloudKit. Back up saves before changing "
                "signing accounts or installation methods.",
            "versions": [version], "appPermissions": {"entitlements": [], "privacy": privacy},
        }], "news": [],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--release", type=pathlib.Path, required=True)
    parser.add_argument("--ipa", type=pathlib.Path, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--icon", type=pathlib.Path, required=True)
    args = parser.parse_args()
    source = make_source(json.loads(args.release.read_text()), args.ipa)
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / "source.json").write_text(json.dumps(source, indent=2) + "\n")
    shutil.copyfile(args.icon, args.output / "icon.png")
    shutil.copyfile(pathlib.Path(__file__).resolve().parents[1] / "docs/apple-source/index.html",
                    args.output / "index.html")
    print("Verified public iOS catalog generated")


if __name__ == "__main__":
    main()
