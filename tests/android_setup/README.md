# Android setup regression tests

Run from the repository root with JDK 17:

```sh
mkdir -p build/setup-tests
javac -d build/setup-tests \
  Android/app/src/main/java/com/dishii/soh/SetupAssets.java \
  Android/app/src/main/java/com/dishii/soh/SetupGate.java \
  Android/app/src/main/java/com/dishii/soh/SetupDiagnostics.java \
  tests/android_setup/SetupAssetsTest.java \
  tests/android_setup/SetupDiagnosticsTest.java
java -cp build/setup-tests com.dishii.soh.SetupAssetsTest
java -cp build/setup-tests com.dishii.soh.SetupDiagnosticsTest
```

The checks cover fresh setup, no-op upgrades, stale completion markers,
interrupted archive replacement, preservation of user data, and validation
of the ROM-specific extraction files in private storage.

The diagnostic tests cover startup blocking after failure, cancellation, successful
setup, redaction of local paths, and persistence of the failure report.

For a debug-only on-device failure test, launch MainActivity with the boolean
intent extra `soh_setup_failure=true`. This injects a support-file write error
before replacing support files. Confirm that the error identifies the operation
and relative file, Share details opens the Android share sheet, returning from
sharing preserves the dialog, and Close exits without starting ROM extraction.
Relaunch with `soh_setup_failure=false` to check normal startup. The injection is
disabled in release builds. No report is transmitted automatically.

On-device upgrade checks should also confirm that an unchanged extractor file
and the user's ROM archive retain their timestamps and checksums after both a
code-only update and a support-archive refresh. Test in the separate preview app
before replacing the released application.
