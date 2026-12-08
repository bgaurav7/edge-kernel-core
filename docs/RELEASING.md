# Releasing EdgeKernel core

A release publishes three Android libraries to Maven Central and one Swift package (four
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
3. **Signing key.** Make a key used only for releases, not your personal identity key, so a leak
   costs one revocable key: `gpg --full-generate-key`, signing with the primary key (Central's docs
   say a separate signing subkey cannot be verified), then send the public key to
   keyserver.ubuntu.com or keys.openpgp.org. Keep a revocation certificate somewhere safe.
4. **GitHub environment `release`.** Settings, Environments, New: add the owner as required reviewer.
   Add these environment secrets (never put them in a file or a chat):
   - `ORG_GRADLE_PROJECT_signingKey`: `gpg --armor --export-secret-keys <KEYID>`
   - `ORG_GRADLE_PROJECT_signingPassword`: the key passphrase
   - `CENTRAL_PORTAL_TOKEN`: the Base64 value from step 2
   Without required reviewers there is no approval step and the Swift release goes public on a tag
   push, so check them before every tag (Settings, Environments, release).

## Where releases go

| Kind | iOS | Android | Maven Central |
|---|---|---|---|
| Pre-release `X.Y.Z-rc.N`, for testing | GitHub prerelease | AARs attached to it, or the SDK's local core override | no |
| Stable `X.Y.Z` | GitHub release | Maven Central | yes |

Maven Central has monthly limits on size, file count and release count (see the Usage Center at
https://central.sonatype.com/publishing/usage). `0.1.0` used about 36 MB of an 80 MB size limit, so
send only stable versions there, ideally at most one a month.

Pre-releases are **not supported by the workflows yet**: `scripts/check-version.sh` and the release
workflow accept `X.Y.Z` only, and a stable tag always uploads to Central. Add the pre-release path
before the first one. The steps below are for stable releases.

## Each release

1. **Bump.** `make set-version VERSION=X.Y.Z`, open a PR, merge. `scripts/check-version.sh vX.Y.Z`
   must pass; CI runs `scripts/check-version.sh --no-tag` on every push.
2. **Prepare (owner).** Actions, "Release prepare", Run workflow with `X.Y.Z`. It builds the
   xcframeworks once, zips them and creates a **draft** release `vX.Y.Z` holding the zips,
   `checksums.txt` and a generated `Package.swift`. Nothing is public.
3. **Commit the manifest.** Download `Package.swift` from the draft, put it at the repository root,
   open a PR, merge. It points at `releases/download/vX.Y.Z/...` with the zips' checksums, so SwiftPM
   can resolve the package by URL. A local rehearsal (root manifest beside CMake, tag `vX.Y.Z`
   matching `exact: "X.Y.Z"`) worked; the download of the zips from GitHub is **Unverified**
   until the first release is consumed.
4. **Tag (owner).** First check whether the draft already created the tag:
   `git ls-remote --tags origin vX.Y.Z`. Whether a draft creates it is **Unverified**. If it exists
   it points at the pre-manifest commit and must be deleted (an owner decision: it is a deletion
   on the remote) before `git tag vX.Y.Z <merge commit> && git push origin vX.Y.Z`. The tag must
   be on the commit that contains `Package.swift`.
5. **The workflow runs.** "Release" checks the version files, smoke-builds the Android AARs and stops
   at the `release` environment.
6. **Approve (owner).** Review and approve the `publish` job. It then verifies the draft's zips
   against `Package.swift`, builds the signed Central bundle, uploads it to Central (validation only,
   `USER_MANAGED`) and waits for `VALIDATED`, then re-downloads and re-verifies the draft zips and makes the GitHub release public.
7. **Publish on Central (owner).** In the Central portal, check the validated deployment and press
   Publish. This cannot be undone.
8. **Check.** Actions, "Release check", Run workflow with `X.Y.Z`: a fresh Android project and a fresh
   Swift package build against the published artifacts. The release is done when both pass.
9. **Smoke test.** With a model on disk and a booted simulator or emulator (an emulator needs about 7 GB
   free storage for a 2.6 GB model):

   ```bash
   scripts/smoke-test.sh X.Y.Z ios path/to/model.litertlm
   scripts/smoke-test.sh X.Y.Z android path/to/model.litertlm
   ```

   It loads the model, generates, cancels a stream and closes the session. CI does not run it.

## First release, in order (owner)

Run these in a terminal you trust. Do not paste secrets into chat or files.

1. **Signing key.** Make it, publish the public half, keep a revocation certificate:
   ```bash
   mkdir -m 700 "$HOME/.gnupg-ek"        # gpg does not create a custom home itself
   export GNUPGHOME="$HOME/.gnupg-ek"   # keep the path short: gpg-agent sockets have a length limit
   gpg --full-generate-key               # RSA 4096, no expiry or 2y; the primary key signs
   gpg --list-secret-keys --keyid-format long
   gpg --keyserver keyserver.ubuntu.com --send-keys <KEYID>
   gpg --output revoke.asc --gen-revoke <KEYID>
   ```
2. **Environment `release`.** Settings, Environments, New environment, add yourself as required reviewer.
3. **Secrets.** `gh secret set` reads the value from stdin, so it stays out of shell history:
   ```bash
   gpg --armor --export-secret-keys <KEYID> | gh secret set ORG_GRADLE_PROJECT_signingKey --env release -R bgaurav7/edge-kernel-core
   gh secret set ORG_GRADLE_PROJECT_signingPassword --env release -R bgaurav7/edge-kernel-core   # type the passphrase, Ctrl-D
   printf '%s' "$(printf '%s' 'USERNAME:PASSWORD' | base64)" | gh secret set CENTRAL_PORTAL_TOKEN --env release -R bgaurav7/edge-kernel-core
   ```
   Replace `USERNAME:PASSWORD` with the portal token pair, typed in your terminal only.
4. **Merge order.** The workflows must be on `main` before you can run them:
   the independent fixes first (session close, engine config, lint hashes), then the release
   workflow PR, then retarget the version-bump PR to `main` and merge it.
5. **Prepare dry run.** Actions, "Release prepare", Run workflow with `0.1.0`. Check the draft
   release holds four zips, `checksums.txt` and `Package.swift`.
6. Continue with "Each release" from step 3.

## Local checks (no secrets, no publishing)

| Command | What it proves |
|---|---|
| `scripts/test-check-version.sh` | the tag and version-file check |
| `scripts/test-package-swift.sh` | zips, checksums, manifest, verify |
| `scripts/test-bundle-ios-gemma.sh` (macOS) | the Gemma library is packaged, linked and signed, and no build-machine path stays in the frameworks |
| `scripts/test-check-release-package.sh` | the package check and its fixtures (dry run) |
| `cd platforms/android && ./gradlew centralBundle -PedgeKernelVersion=X.Y.Z` | the signed bundle, with `ORG_GRADLE_PROJECT_signingKey` and `..._signingPassword` set; refuses to run unsigned or for a SNAPSHOT |
| `scripts/check-release-package.sh X.Y.Z android` (Linux or macOS) and `... ios` (macOS only) | the package check against a real release; with no platform it runs both and fails on Linux |

## Not covered yet

Device and simulator smoke tests before a release (roadmap M3). Intel simulators are not supported:
the xcframeworks hold `ios-arm64` and `ios-arm64-simulator` only.
