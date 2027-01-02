#!/bin/bash
# Run from the checkout on a Mac with Xcode and an iOS simulator runtime.
set -euo pipefail
cd "$(dirname "$0")/.."
phase="${1:-all}"
case "$phase" in
    all) work="$(mktemp -d)" ;;
    check|device|simulator|launch) work="${RUNNER_TEMP:?}/darkroom-checks"; mkdir -p "$work" ;;
    *) exit 2 ;;
esac
if [[ "$phase" == check || "$phase" == all ]]; then python3 ipad/package.py; fi
cd build/iPad/DigitalDarkroom.swiftpm
cleanup() {
    if [[ -n "${udid:-}" ]]; then
        xcrun simctl shutdown "$udid" 2>/dev/null || :
        xcrun simctl delete "$udid" || :
    fi
    if [[ "$phase" == all ]]; then rm -rf "$work"; fi
}
trap cleanup EXIT
if [[ "$phase" == check || "$phase" == all ]]; then
# Fail early on missing iPhoneOS API and C bridge changes.
echo 'module DarkroomCore { header "Darkroom.h" export * }' > "$work/module.modulemap"
cp Engine/include/Darkroom.h "$work"
xcrun --sdk iphoneos swiftc -sdk "$(xcrun --sdk iphoneos --show-sdk-path)" -target arm64-apple-ios17.0 -swift-version 5 -I "$work" -typecheck -whole-module-optimization App/*.swift
echo "DDCHECK iPadOS type check passed"
fi
if [[ "$phase" == device || "$phase" == all ]]; then
xcodebuild -scheme DigitalDarkroom -destination 'generic/platform=iOS' -derivedDataPath "$work/device" CODE_SIGNING_ALLOWED=NO -quiet build
echo "DDCHECK arm64 device build passed"
fi
if [[ "$phase" == simulator || "$phase" == all ]]; then
xcodebuild -scheme DigitalDarkroom -destination 'generic/platform=iOS Simulator' -derivedDataPath "$work/simulator" CODE_SIGNING_ALLOWED=NO -quiet build
fi
if [[ "$phase" != launch && "$phase" != all ]]; then exit 0; fi
app="$(find "$work/simulator/Build/Products" -name DigitalDarkroom.app -type d | head -1)"
test -n "$app"
platform="$(xcrun simctl list runtimes -j | python3 -c 'import json,sys;print([x["identifier"] for x in json.load(sys.stdin)["runtimes"] if x["isAvailable"] and ".iOS-" in x["identifier"]][-1])')"
device="$(xcrun simctl list devicetypes -j | python3 -c 'import json,sys;print(next(x["identifier"] for x in json.load(sys.stdin)["devicetypes"] if "iPad Pro 11-inch" in x["name"]))')"
udid="$(xcrun simctl create "DigitalDarkroom CI" "$device" "$platform")"
xcrun simctl boot "$udid"
xcrun simctl bootstatus "$udid" -b
xcrun simctl install "$udid" "$app"
bundle=$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" "$app/Info.plist")
xcrun simctl launch "$udid" "$bundle" --dd-check
container="$(xcrun simctl get_app_container "$udid" "$bundle" data)"
result="$container/Documents/check.txt"
for i in {1..70}; do
    if [[ -f "$result" ]]; then
        cat "$result"
        grep -q '^DDCHECK PASS' "$result"
        exit 0
    fi
    sleep 2
done
echo 'iPad integration test did not finish' >&2
exit 1
