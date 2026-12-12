#!/bin/bash
# Signs a downloaded Workshop update with this Mac's own signing certificate before it's swapped in.
# macOS remembers permissions (Keychain "Always Allow", App Management) against the app's signature.
# Every build used to have a different one-off signature, so macOS asked again after every update.
# Signed with the same certificate each time, it asks once and then never again.
#
#   resign.sh <folder for the signing keychain> <path to the new .app>
# The certificate and its private keychain are made the first time and then reused. Nothing leaves this Mac.
set -euo pipefail
DIR="$1"; APP="$2"
KC="$DIR/pspl-sign.keychain-db"; PASSF="$DIR/kc.pass"; IDF="$DIR/id.sha1"
mkdir -p "$DIR"; chmod 700 "$DIR"

if [ ! -s "$IDF" ] || [ ! -f "$KC" ]; then
  rm -f "$KC" "$IDF"
  T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
  head -c 24 /dev/urandom | base64 | tr -d '/+=' > "$PASSF"; chmod 600 "$PASSF"
  P="$(cat "$PASSF")"
  cat > "$T/cfg" <<'EOF'
[req]
distinguished_name = dn
prompt = no
x509_extensions = ext
[dn]
CN = PocketSPL Workshop (this Mac)
[ext]
basicConstraints = critical,CA:false
keyUsage = critical,digitalSignature
extendedKeyUsage = critical,codeSigning
EOF
  /usr/bin/openssl req -x509 -newkey rsa:2048 -nodes -days 36500 -config "$T/cfg" -keyout "$T/k.pem" -out "$T/c.pem" 2>/dev/null
  /usr/bin/openssl pkcs12 -export -inkey "$T/k.pem" -in "$T/c.pem" -out "$T/id.p12" -passout pass:pspl 2>/dev/null
  security create-keychain -p "$P" "$KC"
  security set-keychain-settings "$KC"                      # never locks itself
  security unlock-keychain -p "$P" "$KC"
  security import "$T/id.p12" -k "$KC" -P pspl -T /usr/bin/codesign >/dev/null
  security set-key-partition-list -S apple-tool:,apple: -s -k "$P" "$KC" >/dev/null 2>&1 || true
  /usr/bin/openssl x509 -in "$T/c.pem" -noout -fingerprint -sha1 | sed 's/.*=//; s/://g' > "$IDF"
fi

P="$(cat "$PASSF")"; ID="$(cat "$IDF")"
security unlock-keychain -p "$P" "$KC"
# codesign only finds the certificate through the keychain list: add ours for the moment, then put the list back
OLD=(); while IFS= read -r k; do k="${k#"${k%%[![:space:]]*}"}"; k="${k%\"}"; k="${k#\"}"; [ -n "$k" ] && [ "$k" != "$KC" ] && OLD+=("$k"); done < <(security list-keychains -d user)
restore() { security list-keychains -d user -s "${OLD[@]}"; }
trap 'restore; rm -rf "${T:-/nonexistent}"' EXIT
security list-keychains -d user -s "${OLD[@]}" "$KC"
codesign --force --deep --sign "$ID" "$APP"
restore
codesign --verify --deep "$APP"
echo "signed $ID"
