#!/bin/bash
set -euo pipefail

build_dir="${BUILD_DIR:-build}"
dist_dir="${DIST_DIR:-dist}"
mkdir -p "$dist_dir"
dist_dir="$(cd "$dist_dir" && pwd)"
app="$dist_dir/Battaglia Navale.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$build_dir/BattagliaNavale" "$app/Contents/MacOS/BattagliaNavale"
cp -R resources "$app/Contents/Resources/"
cp resources/BNicon.icns "$app/Contents/Resources/BNicon.icns"

cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key>
  <string>BattagliaNavale</string>
  <key>CFBundleIdentifier</key><string>com.igliepop.battaglianavale</string>
  <key>CFBundleName</key><string>Battaglia Navale</string>
  <key>CFBundleIconFile</key><string>BNicon</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

cmake "-DAPP=$app" "-DSEARCH_DIRS=$(brew --prefix)/lib;$(brew --prefix raylib)/lib;$(brew --prefix sfml)/lib" -P .github/packaging/BundleMac.cmake

# Launch from Resources so the game's relative texture paths resolve.
mv "$app/Contents/MacOS/BattagliaNavale" "$app/Contents/MacOS/BattagliaNavale-bin"
cat > "$app/Contents/MacOS/BattagliaNavale" <<'LAUNCHER'
#!/bin/bash
cd "$(dirname "$0")/../Resources"
exec "../MacOS/BattagliaNavale-bin" "$@"
LAUNCHER
chmod +x "$app/Contents/MacOS/BattagliaNavale"
codesign --force --deep --sign - "$app"

pkgbuild --component "$app" --install-location /Applications \
  --identifier com.igliepop.battaglianavale.pkg --version 1.0 \
  "$dist_dir/BattagliaNavale-macOS-$(uname -m)-build-${GITHUB_RUN_NUMBER:-local}.pkg"
