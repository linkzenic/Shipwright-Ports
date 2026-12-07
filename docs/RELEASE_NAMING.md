# Public release asset naming

Use the unified release tag, without its leading `v`, in every public asset filename.

For `v9.3.2-ports.1`:

- `Ship-of-Harkinian-9.3.2-ports.1-Android.apk`
- `Ship-of-Harkinian-9.3.2-ports.1-iOS-unsigned.ipa`
- `Ship-of-Harkinian-9.3.2-ports.1-tvOS-unsigned.ipa`

The publish workflow runs `scripts/name-release-assets.py` using `RELEASE_TAG` before uploading assets. Future release workflows must retain this step. Increment the ports revision for a new ports release on the same upstream version; start at `ports.1` for a new upstream version.

Internal Android version codes/version names and Apple bundle versions are separate from these download filenames. Renaming an existing asset must not alter its binary content or move the release tag. Use GitHub's asset metadata rename operation instead of downloading and uploading again.
