#!/bin/bash
set -euo pipefail
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
fail() { echo "$*" >&2; exit 1; }
[[ $(sysctl -n hw.optional.arm64) == 1 && $(sw_vers -productVersion | cut -d. -f1) -ge 13 ]] || fail "Requires Apple silicon and macOS 13+"
version=1.2.3
sha=fe907873ef11e9b45747702528dfea6caa4283e89894e177b7cb9447769b0133
name='R WorldSDR.app'
dir="$HOME/Applications"
if [[ ! -e "$dir/$name" && -e "/Applications/$name" ]]; then dir=/Applications; fi
mkdir -p "$dir"
dest="$dir/$name"
[[ -w "$dir" ]] || fail "Cannot write to $dir"
check_id() {
  [[ ! -L "$1" && $(plutil -extract CFBundleIdentifier raw "$1/Contents/Info.plist") == com.rainygirl.rworldsdr ]] || fail "Unexpected app at $1"
}
if [[ -e "$dest" || -L "$dest" ]]; then
  check_id "$dest"
  current=$(plutil -extract CFBundleShortVersionString raw "$dest/Contents/Info.plist")
  if [[ "$current" == "$version" ]]; then echo "Already installed: $dest ($version)"; exit 0; fi
  [[ $(printf '%s\n' "$version" "$current" | sort -V | tail -1) == "$version" ]] || fail "Newer version installed"
fi
tmp=$(mktemp -d "$dir/.rworldsdr.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
curl -fSL --retry 2 --proto '=https' "https://github.com/rainygirl/rworldsdr/releases/download/mac-$version/R-WorldSDR-macOS.zip" -o "$tmp/app.zip"
[[ $(shasum -a 256 < "$tmp/app.zip" | cut -d' ' -f1) == "$sha" ]] || fail "Checksum mismatch"
ditto -x -k "$tmp/app.zip" "$tmp"
check_id "$tmp/$name"
codesign --verify --deep --strict "$tmp/$name"
[[ $(plutil -extract CFBundleShortVersionString raw "$tmp/$name/Contents/Info.plist") == "$version" ]] || fail "Wrong version"
pgrep -x RWorldSDR >/dev/null && fail "Quit R WorldSDR and retry"
backup="$tmp.backup"
if [[ -e "$dest" ]]; then
  mv "$dest" "$backup"
  echo "Backup: $backup"
fi
if ! mv "$tmp/$name" "$dest"; then
  if [[ -e "$backup" ]]; then mv "$backup" "$dest"; fi
  fail "Installation failed"
fi
echo "Installed: $dest ($version)"
