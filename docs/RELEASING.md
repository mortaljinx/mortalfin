# Releasing Mortalfin

## Once: your public identity

Everything you commit becomes public, with the e-mail address on each commit.

1. On GitHub: Settings > Emails > tick **Keep my email addresses private**, and note the `...@users.noreply.github.com` address.
2. In this project:
   ```bash
   git config user.name "mortaljinx"
   git config user.email "<that no-reply address>"
   ```
3. If commits already exist with another address, rewrite them before the first push:
   ```bash
   git rebase -r --root --exec 'git commit --amend --reset-author --no-edit'
   ```
4. Create `~/.mortalfin-private` (outside the project) with one private word per line: your server's name, your
   domain, a nickname. `ps5/tools/security-check.py` looks for them everywhere, and for the values in `config.h`.

## Each release

1. Set the version in `VERSION` (`1.0.1`, `1.1.0-beta.1`, ...). Every release needs a new one.
2. `python3 ps5/tools/version.py --sync`, then commit everything.
3. `ps5/tools/release.sh`. It stops on anything of yours it finds. It ends with the zip in `dist/release-<version>/`.
4. The Android app, built from the same source with `UNSIGNED=1 android/build.sh`:
   ```bash
   android/sign.sh mortalfin-<version>-unsigned.apk
   ```
   The first time, it makes your release key in `~/.mortalfin-keys/`. **Back that file up with its password, and never
   share or commit it**: without it nobody can update the app they have.
5. **Install that zip on your console and that app on your TV, and try them** before you publish: they are what people get.
6. Tag and push:
   ```bash
   git tag -a 1.0.0 -m "Mortalfin 1.0.0"
   git push origin main 1.0.0
   ```
7. On GitHub: Releases > Draft a new release > choose the tag > tick **This is a pre-release** for a beta > attach
   `Mortalfin-<version>.zip`, `Mortalfin-<version>-androidtv.apk`, `Mortalfin-android.apk` (the address people's Downloader code points to: never leave it out) and `SHA256SUMS` > **Publish** (not draft). Or with the GitHub CLI:
   ```bash
   gh release create 1.0.0 dist/release-1.0.0/Mortalfin-1.0.0.zip dist/release-1.0.0/Mortalfin-1.0.0-androidtv.apk \
     dist/release-1.0.0/Mortalfin-android.apk dist/release-1.0.0/SHA256SUMS --title "Mortalfin 1.0.0" --notes-file docs/release-notes/1.0.0.md
   ```
   Never replace an asset of a published release: its sha256 would no longer match. Make a new version instead.

## The Homebrew Store

The catalog is `blackbearreloaded/ps5-homebrew-catalog` ([rules](https://github.com/blackbearreloaded/ps5-homebrew-catalog/blob/main/docs/submitting.md)).

1. Check that `apps/PPSA99141.json` does not exist there (the title ID must be unique).
2. Fork the catalog with the **mortaljinx** account (the pull request must come from the account that owns the repository).
3. Copy `dist/release-<version>/PPSA99141.json` (written by `release.sh`) to `apps/PPSA99141.json` in your fork.
4. Open a pull request that changes only that file. The "Validate submission" check lists any problem.
5. Later releases: the catalog opens update pull requests itself when it finds a newer GitHub release. Raise `contentVersion` each time (`version.py` does).
