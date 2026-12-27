#!/bin/bash
# Builds "R WorldSDR.app" next to index.html, bundling the current index.html.
set -e
cd "$(dirname "$0")/.."
APP="R WorldSDR.app"
rm -rf "$APP"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
xcrun swiftc -O -target arm64-apple-macos13.0 -o "$APP/Contents/MacOS/RWorldSDR" app/main.swift
cp index.html "$APP/Contents/Resources/index.html"
cp app/icon/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
cat > "$APP/Contents/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>R WorldSDR</string>
  <key>CFBundleDisplayName</key><string>R WorldSDR</string>
  <key>CFBundleIdentifier</key><string>com.rainygirl.rworldsdr</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundleExecutable</key><string>RWorldSDR</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.2.3</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSAppTransportSecurity</key><dict><key>NSAllowsArbitraryLoads</key><true/><key>NSAllowsArbitraryLoadsInWebContent</key><true/></dict>
</dict></plist>
PL
codesign --force -s - "$APP"
echo "built $PWD/$APP"
