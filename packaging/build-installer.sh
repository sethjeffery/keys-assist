#!/bin/bash
set -euo pipefail

if [[ $# -ne 3 ]]; then
    echo "Usage: $0 <universal-build-directory> <installer-version> <output.pkg>" >&2
    exit 2
fi

build_dir=$1
version=$2
output=$3
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
application_id=${DEVELOPER_ID_APPLICATION:-}
installer_id=${DEVELOPER_ID_INSTALLER:-}
if [[ -n "$application_id" && -z "$installer_id" || -z "$application_id" && -n "$installer_id" ]]; then
    echo "Set both DEVELOPER_ID_APPLICATION and DEVELOPER_ID_INSTALLER for a distribution build." >&2
    exit 2
fi

stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/plugins" "$stage/scripts" "$stage/plugin-scripts" "$stage/packages" "$(dirname "$output")"

for plugin in 'PadPlayer:Multitrack Playback' 'PadPlayerV2:Generative Pad' 'Arranger:Arranger'; do
    target=${plugin%%:*}
    name=${plugin#*:}
    bundle="$stage/plugins/$name.component"
    ditto "$build_dir/${target}_artefacts/Release/AU/$name.component" "$bundle"
    executable=$(/usr/libexec/PlistBuddy -c 'Print CFBundleExecutable' "$bundle/Contents/Info.plist")
    lipo "$bundle/Contents/MacOS/$executable" -verify_arch arm64 x86_64

    if [[ -n "$application_id" ]]; then
        codesign --force --timestamp --options runtime --sign "$application_id" "$bundle"
    else
        codesign --force --sign - "$bundle"
    fi
    codesign --verify --strict --all-architectures "$bundle"
done

# Install to the home domain's Components folder even if a plug-in was moved.
pkgbuild --analyze --root "$stage/plugins" "$stage/components.plist"
for index in 0 1 2; do
    /usr/libexec/PlistBuddy -c "Add :$index:BundleIsRelocatable bool false" "$stage/components.plist"
    /usr/libexec/PlistBuddy -c "Set :$index:BundleOverwriteAction upgrade" "$stage/components.plist"
done

install -m 755 "$project_dir/packaging/retire-old-playback" "$stage/plugin-scripts/postinstall"
pkgbuild --root "$stage/plugins" --scripts "$stage/plugin-scripts" --component-plist "$stage/components.plist" \
    --install-location /Library/Audio/Plug-Ins/Components --ownership preserve \
    --identifier com.keysassist.pkg.audiounits --version "$version" "$stage/packages/AudioUnits.pkg"

concert='Auto-Pad Generator Examples.concert'
ditto "$project_dir/Examples/$concert" "$stage/scripts/$concert"
install -m 755 "$project_dir/packaging/install-example-concert" "$stage/scripts/postinstall"
pkgbuild --nopayload --scripts "$stage/scripts" \
    --identifier com.keysassist.pkg.example-concert --version "$version" "$stage/packages/ExampleConcert.pkg"

set --
if [[ -n "$installer_id" ]]; then
    set -- --sign "$installer_id" --timestamp
fi
productbuild --distribution "$project_dir/packaging/Distribution.xml" \
    --package-path "$stage/packages" "$@" "$output"
