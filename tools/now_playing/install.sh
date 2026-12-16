#!/bin/sh
# Builds the now-playing helper and starts it now and at every login.
# Run it again after changing the helper. Needs Xcode's command line tools.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
label=local.macropad.now-playing
app="$HOME/Applications/Macropad Now Playing.app"
agent="$HOME/Library/LaunchAgents/$label.plist"

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$(dirname "$agent")"
cp "$here/Info.plist" "$app/Contents/"
cp "$here/track.js" "$app/Contents/Resources/"
swiftc -O "$here/main.swift" -o "$app/Contents/MacOS/now-playing"
codesign --force --sign - "$app"

cat > "$agent" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$label</string>
    <key>ProgramArguments</key>
    <array><string>$app/Contents/MacOS/now-playing</string></array>
    <key>RunAtLoad</key><true/>
    <key>KeepAlive</key><true/>
    <key>StandardErrorPath</key><string>$HOME/Library/Logs/macropad-now-playing.log</string>
</dict>
</plist>
EOF
launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
launchctl bootstrap "gui/$(id -u)" "$agent"
