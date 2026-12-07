# Releasing EdgeKernel core

A release publishes three Android libraries to Maven Central and one Swift package (three
xcframeworks) to a GitHub release. There is no CocoaPods. Versions are never reused: a bad
release is replaced by the next version, not republished.

Only the owner runs the steps marked **owner**. Nothing publishes without the approval in step 6
and the Publish click in step 7.

## One-time setup (owner)

1. **Maven Central account and namespace.** Sign in at https://central.sonatype.com with GitHub and
   make sure `io.github.bgaurav7` shows as Verified (View Namespaces; add it and verify with a
   temporary public repository if it does not).
2. **Portal token.** Generate a user token at https://central.sonatype.com/usertoken. The portal shows
   a username and a password; store the Base64 of `username:password` as the secret in step 4.
3. **Signing key.** `gpg --full-generate-key`, signing with the primary key (no separate signing
   subkey), then send the public key to keyserver.ubuntu.com or keys.openpgp.org.
4. **GitHub environment `release`.** Settings, Environments, New: add the owner as required reviewer.
   Add these environment secrets (never put them in a file or a chat):
   - `ORG_GRADLE_PROJECT_signingKey`: `gpg --armor --export-secret-keys <KEYID>`
   - `ORG_GRADLE_PROJECT_signingPassword`: the key passphrase
   - `CENTRAL_PORTAL_TOKEN`: the Base64 value from step 2
   Without the environment, GitHub creates one with no approval step.

## Each release

1. **Bump.** `make set-version VERSION=X.Y.Z`, open a PR, merge. `scripts/check-version.sh vX.Y.Z`
   must pass; CI runs `scripts/check-version.sh --no-tag` on every push.
2. **Prepare (owner).** Actions, "Release prepare", Run workflow with `X.Y.Z`. It builds the
   xcframeworks once, zips them and creates a **draft** release `vX.Y.Z` holding the zips,
   `checksums.txt` and a generated `Package.swift`. Nothing is public.
3. **Commit the manifest.** Download `Package.swift` from the draft, put it at the repository root,
   open a PR, merge. It points at `releases/download/vX.Y.Z/...` with the zips' checksums, so SwiftPM
   can resolve the package by URL (a root manifest for this is **Unverified** until the first
   release is consumed).
4. **Tag (owner).** `git tag vX.Y.Z <merge commit> && git push origin vX.Y.Z`.
5. **The workflow runs.** "Release" checks the version files, smoke-builds the Android AARs and stops
   at the `release` environment.
6. **Approve (owner).** Review and approve the `publish` job. It then verifies the draft's zips
   against `Package.swift`, builds the signed Central bundle, uploads it to Central (validation only,
   `USER_MANAGED`) and waits for `VALIDATED`, then makes the GitHub release public.
7. **Publish on Central (owner).** In the Central portal, check the validated deployment and press
   Publish. This cannot be undone.
8. **Check.** Actions, "Release check", Run workflow with `X.Y.Z`: a fresh Android project and a fresh
   Swift package build against the published artifacts. The release is done when both pass.

## Local checks (no secrets, no publishing)

| Command | What it proves |
|---|---|
| `scripts/test-check-version.sh` | the tag and version-file check |
| `scripts/test-package-swift.sh` | zips, checksums, manifest, verify |
| `scripts/test-check-release-package.sh` | the package check and its fixtures (dry run) |
| `cd platforms/android && ./gradlew centralBundle -PedgeKernelVersion=X.Y.Z` | the signed bundle, with `ORG_GRADLE_PROJECT_signingKey` and `..._signingPassword` set; refuses to run unsigned or for a SNAPSHOT |
| `scripts/check-release-package.sh X.Y.Z` | the package check against a real release |

## Not covered yet

Device and simulator smoke tests before a release (roadmap M3). Intel simulators are not supported:
the xcframeworks hold `ios-arm64` and `ios-arm64-simulator` only.
