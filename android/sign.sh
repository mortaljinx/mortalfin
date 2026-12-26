#!/usr/bin/env bash
# Signs the Android app for release:   android/sign.sh mortalfin-<version>-unsigned.apk
#
# The key is made the first time, outside the project (~/.mortalfin-keys/mortalfin-release.jks), with a password you choose.
# Android only updates an app with one signed by the same key. So: back that file up with its password, and never share either.
# Lose it, and everybody has to remove the app before they can install the next version.
#
# Needs keytool and apksigner (Ubuntu: sudo apt install default-jre-headless apksigner).
# Writes dist/release-<version>/Mortalfin-<version>-androidtv.apk, and the same file as Mortalfin-android.apk: that name never
# changes, so .../releases/latest/download/Mortalfin-android.apk (and the Downloader code for it) is always the newest one.
# Both are added to SHA256SUMS there. Run it after
# ps5/tools/release.sh, which empties that folder.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
apk=${1:?"which file? android/sign.sh mortalfin-<version>-unsigned.apk"}
key=${MORTALFIN_KEY:-$HOME/.mortalfin-keys/mortalfin-release.jks}
version=$(head -1 "$root/VERSION")
die() { echo "sign.sh: $*" >&2; exit 1; }
[[ -f $apk ]] || die "no such file: $apk"
for tool in keytool apksigner; do
    command -v $tool > /dev/null || die "$tool is missing: sudo apt install default-jre-headless apksigner"
done
[[ $(basename "$apk") == mortalfin-"$version"-unsigned*.apk ]] || die "this project is at version $version, the file is $(basename "$apk")"
case $(realpath -m "$key") in "$root"/*) die "keep the key outside the project";; esac
if [[ ! -f $key ]]; then
    echo "Making your release key: $key"
    echo "Choose a password (6 characters or more) and keep it somewhere safe."
    (umask 077; mkdir -p "$(dirname "$key")"
     keytool -genkeypair -keystore "$key" -storetype PKCS12 -alias mortalfin -keyalg RSA -keysize 4096 -validity 18250 -dname "CN=Mortalfin") ||
        { rm -f "$key"; die "no key was made"; }
    echo
    echo "Now the same password again, to sign with it."
fi
out=$root/dist/release-$version
mkdir -p "$out"
name=Mortalfin-$version-androidtv.apk
new=$out/.$name.new
trap 'rm -f "$new" "$new.idsig"' EXIT
apksigner sign --ks "$key" --ks-key-alias mortalfin --v4-signing-enabled false --out "$new" "$apk"
apksigner verify --min-sdk-version 29 "$new" || die "the signed file does not verify"
print=$(apksigner verify --print-certs "$new" | sed -n 's/.*certificate SHA-256 digest: //p' | head -1)
mv "$new" "$out/$name"
always=Mortalfin-android.apk
cp "$out/$name" "$out/$always"
sums=$out/SHA256SUMS
touch "$sums"
{ grep -v -e "  $name\$" -e "  $always\$" "$sums" || true; (cd "$out" && sha256sum "$name" "$always"); } > "$sums.new"
mv "$sums.new" "$sums"
echo "Signed: $out/$name (and the same as $always)"
echo "Key fingerprint (the same for every release, safe to publish): $print"
