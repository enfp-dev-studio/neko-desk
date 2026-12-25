#!/usr/bin/env bash
# Builds, signs, notarises and packs build/Neko-Desk.dmg. For the maintainer's own Mac; keys never go to GitHub.
# Needs NEKO_SIGN_IDENTITY (a Developer ID certificate in the keychain), uv, and an App Store Connect API key in
# NOTARY_KEY (path), NOTARY_KEY_ID and NOTARY_ISSUER. With --unnotarised it stops short of sending anything to Apple.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${NEKO_SIGN_IDENTITY:?a Developer ID certificate}"
app="build/Neko Desk.app" dmg=build/Neko-Desk.dmg

notarise() {
    xcrun notarytool submit "$1" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" --wait
}

./build.sh
codesign --verify --strict --deep "$app"
if [ "${1:-}" != --unnotarised ]; then # the app carries its own ticket, so it opens without a connection too
    ditto -c -k --keepParent "$app" build/notarise.zip
    notarise build/notarise.zip
    rm build/notarise.zip
    xcrun stapler staple "$app"
fi
rm -f "$dmg"
uvx dmgbuild@2.0.0 -s mac/dmg_settings.py "Neko Desk" "$dmg"
codesign --sign "$NEKO_SIGN_IDENTITY" --timestamp "$dmg"
if [ "${1:-}" != --unnotarised ]; then
    notarise "$dmg"
    xcrun stapler staple "$dmg"
    spctl --assess --type open --context context:primary-signature --verbose "$dmg"
fi
echo "$PWD/$dmg"
