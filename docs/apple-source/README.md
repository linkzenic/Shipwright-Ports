# Apple app source maintenance

Public catalog: https://linkzenic.github.io/Shipwright-Ports/source.json

The catalog supports SideStore and AltStore Classic, not AltStore PAL. It lists
only iOS. The landing page explains manual tvOS installation with AltServer.

`Publish Apple App Source` runs from `main` after a published/edited release,
after successful completion of `Android, iOS and tvOS Release Builds`, on source
changes, or by manual dispatch. The workflow-run trigger handles releases created
by the build workflow's GitHub token, which do not trigger another release workflow.
If the release build workflow is renamed, update this trigger too.

The workflow reads the latest stable release from Linkzenic/Shipwright-Ports,
downloads its standard iOS IPA on a GitHub runner, validates its GitHub asset
checksum, size, identity, version, privacy, and unsigned packaging, and publishes
only the generated website/catalog. IPAs stay on GitHub Releases. A failed check
leaves the previous Pages deployment in place. Drafts and prereleases are excluded.

Version and build fields must match the IPA. Keep incrementing the internal Apple
build number for each published update, even when the upstream version is unchanged.
The marketing version uses the shared `9.x.y-ports.n` release identifier.

The source icon is pinned to the standard icon in the published 9.3.2 release
commit, not the current local artwork. Never use private tvOS branding or personal
screenshots. Source screenshots are intentionally omitted until reviewed public
screenshots are available.

The current public packages are fully unsigned and contain no app extensions;
the catalog therefore declares no bundled entitlements. Privacy descriptions are
read from the IPA. Signed packages or extensions need a separate permissions audit
before changing these constraints. Cloud-enabled private builds must never enter
this source.

Before every manual remote write, confirm the active account is `linkzenic`, the
destination is `linkzenic/Shipwright-Ports`, and all resource names are project-native.
GitHub Actions uses its repository-scoped token and checks the initiating account
and repository before publishing. No personal signing credentials are needed.

Validation: `python3 -m unittest discover -s tests/apple_source -v`.
After deployment, check the public source, icon, and download URLs, then test adding
the source and installing/updating through both clients on a device. Back up saves
before changing signing accounts or installation methods.
