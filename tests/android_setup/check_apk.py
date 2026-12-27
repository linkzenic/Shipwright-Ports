"""Check the final APK, not just Gradle's inputs: aapt can filter asset names."""
from hashlib import sha256
from pathlib import PurePosixPath
from sys import argv
from zipfile import ZipFile

with ZipFile(argv[1]) as apk:
    names = set(apk.namelist())
    support = apk.read("assets/soh.o2r")
    assert support and sha256(support).hexdigest() == apk.read("assets/setup/soh.sha256").decode()
    prefix = "assets/assets/"
    variants = {line.split()[1] for line in apk.read(prefix + "config.yml").decode().splitlines()
                if line.startswith("  path:")}
    assert len(variants) == 14
    for variant in variants:
        manifest = apk.read(f"assets/setup/{variant}.list").decode().splitlines()
        expected = {name for name in names if name.startswith(prefix + variant + "/") and not name.endswith("/")}
        assert expected and manifest[0].endswith(" config.yml")
        expected.add(prefix + "config.yml")
        for entry in manifest:
            size, path = entry.split(" ", 1)
            assert ".." not in PurePosixPath(path).parts
            expected.remove(prefix + path)
            assert len(apk.read(prefix + path)) == int(size)
        assert not expected
    print(f"PASS: support archive and all {len(variants)} packaged extraction manifests")
