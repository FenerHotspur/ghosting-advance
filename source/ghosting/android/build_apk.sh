#!/bin/sh
# Builds dist/Ghosting-<version>.apk from dist/ghosting-web.html.
# Needs (Debian/Ubuntu): aapt dalvik-exchange zipalign apksigner android-sdk-platform-23 openjdk-17-jdk-headless
# Signing key: $GHOSTING_KEYSTORE (default ../keys/ghosting.keystore outside the repo), password in $GHOSTING_KEYPASS.
# Keep the same key for every release, or phones will refuse to install updates over the old version.
set -e
cd "$(dirname "$0")"
VER=$(sed -n 's/.*android:versionName="\([^"]*\)".*/\1/p' AndroidManifest.xml)
JAR=/usr/lib/android-sdk/platforms/android-23/android.jar
KS=${GHOSTING_KEYSTORE:-../../keys/ghosting.keystore}
B=../dist/apkbuild
rm -rf $B && mkdir -p $B/classes $B/assets
cp ../dist/ghosting-web.html $B/assets/index.html
javac -nowarn -source 8 -target 8 -bootclasspath $JAR -d $B/classes src/dk/sefblood/ghosting/MainActivity.java 2>&1 | grep -v "warning: \[options\]" || true
dalvik-exchange --dex --min-sdk-version=21 --output=$B/classes.dex $B/classes
aapt package -f -M AndroidManifest.xml -S res -A $B/assets -I $JAR -F $B/unsigned.apk
(cd $B && aapt add unsigned.apk classes.dex >/dev/null)
zipalign -f -p 4 $B/unsigned.apk $B/aligned.apk
if [ ! -f "$KS" ]; then
  mkdir -p "$(dirname "$KS")"
  : "${GHOSTING_KEYPASS:?set GHOSTING_KEYPASS to create a new signing key}"
  keytool -genkeypair -keystore "$KS" -alias ghosting -keyalg RSA -keysize 2048 -validity 10000 \
    -storepass "$GHOSTING_KEYPASS" -keypass "$GHOSTING_KEYPASS" -dname "CN=SefBlood, O=Ghosting, C=DK"
fi
apksigner sign --ks "$KS" --ks-key-alias ghosting --ks-pass env:GHOSTING_KEYPASS --key-pass env:GHOSTING_KEYPASS \
  --v4-signing-enabled false --out ../dist/Ghosting-$VER.apk $B/aligned.apk
apksigner verify --print-certs ../dist/Ghosting-$VER.apk | head -2
rm -rf $B
ls -l ../dist/Ghosting-$VER.apk
