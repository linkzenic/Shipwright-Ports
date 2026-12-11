import copy
import hashlib
import importlib.util
import pathlib
import plistlib
import tempfile
import unittest
import zipfile

spec = importlib.util.spec_from_file_location("apple_source", pathlib.Path(__file__).resolve().parents[2] / "scripts/apple-source.py")
source = importlib.util.module_from_spec(spec)
spec.loader.exec_module(source)


class SourceTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.ipa = pathlib.Path(self.temp.name) / "test.ipa"
        self.info = {
            "CFBundleIdentifier": source.BUNDLE, "CFBundleName": "Ship of Harkinian",
            "CFBundleDisplayName": "Ship of Harkinian", "SOHCloudKitProvisionedBuild": False,
            "CFBundleSupportedPlatforms": ["iPhoneOS"], "CFBundleShortVersionString": "9.3.2",
            "CFBundleVersion": "22", "MinimumOSVersion": "15.0",
            "NSLocalNetworkUsageDescription": "Transfer files over your local network.",
        }
        self.release = {
            "draft": False, "prerelease": False, "tag_name": "v9.3.2-ports.1",
            "html_url": f"https://github.com/{source.REPO}/releases/tag/v9.3.2-ports.1",
            "published_at": "2026-12-07T06:38:00Z", "assets": [{
                "name": "Ship-of-Harkinian-9.3.2-ports.1-iOS-unsigned.ipa", "state": "uploaded",
                "browser_download_url": f"https://github.com/{source.REPO}/releases/download/v9.3.2-ports.1/Ship-of-Harkinian-9.3.2-ports.1-iOS-unsigned.ipa",
            }],
        }
        self.write_ipa()

    def write_ipa(self, extra=None):
        with zipfile.ZipFile(self.ipa, "w") as archive:
            archive.writestr("Payload/Ship of Harkinian.app/Info.plist", plistlib.dumps(self.info))
            if extra:
                archive.writestr(extra, b"test")
        self.release["assets"][0].update(size=self.ipa.stat().st_size,
            digest="sha256:" + hashlib.sha256(self.ipa.read_bytes()).hexdigest())

    def test_valid_source(self):
        result = source.make_source(self.release, self.ipa)
        app = result["apps"][0]
        self.assertEqual(app["versions"][0]["buildVersion"], "22")
        self.assertEqual(app["versions"][0]["marketingVersion"], "9.3.2-ports.1")
        self.assertEqual(app["appPermissions"]["privacy"]["NSLocalNetworkUsageDescription"], self.info["NSLocalNetworkUsageDescription"])
        self.assertNotIn("marketplaceID", app)
        self.assertEqual(len(result["apps"]), 1)

    def test_reject_unpublished(self):
        for key in ("draft", "prerelease"):
            release = copy.deepcopy(self.release)
            release[key] = True
            with self.assertRaises(ValueError):
                source.make_source(release, self.ipa)

    def test_reject_wrong_destination(self):
        self.release["html_url"] = "https://github.com/example/other/releases/tag/v9.3.2-ports.1"
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_checksum(self):
        self.release["assets"][0]["digest"] = "sha256:" + "0" * 64
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_size(self):
        self.release["assets"][0]["size"] += 1
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_private_or_unsafe_files(self):
        for path in ("Payload/Ship of Harkinian.app/embedded.mobileprovision",
                     "Payload/Ship of Harkinian.app/BundledMods/mod.bin",
                     "Payload/Ship of Harkinian.app/game.o2r", "../outside"):
            with self.subTest(path=path):
                self.write_ipa(path)
                with self.assertRaises(ValueError):
                    source.make_source(self.release, self.ipa)

    def test_reject_wrong_platform(self):
        self.info["CFBundleSupportedPlatforms"] = ["AppleTVOS"]
        self.write_ipa()
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_branding(self):
        self.info["CFBundleDisplayName"] = "Private Preview"
        self.write_ipa()
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_cloud_provisioning(self):
        self.info["SOHCloudKitProvisionedBuild"] = True
        self.write_ipa()
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_version_mismatch(self):
        self.info["CFBundleShortVersionString"] = "9.3.1"
        self.write_ipa()
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)

    def test_reject_duplicate_asset(self):
        self.release["assets"].append(copy.deepcopy(self.release["assets"][0]))
        with self.assertRaises(ValueError):
            source.make_source(self.release, self.ipa)


if __name__ == "__main__":
    unittest.main()
