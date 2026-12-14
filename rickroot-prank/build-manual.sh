#!/bin/bash
set -euo pipefail
TC=~/workspace/dfroot-a06/toolchain
export JAVA_HOME=$TC/jdk21
export PATH=$JAVA_HOME/bin:$PATH
SDK=$TC/android-sdk
BT=$SDK/build-tools/36.0.0
APP=~/workspace/rickroot-prank
OUT=$APP/out
rm -rf "$OUT"; mkdir -p "$OUT/gen" "$OUT/classes" "$OUT/dex"
$BT/aapt2 compile --dir $APP/app/src/main/res -o $OUT/res.zip
$BT/aapt2 link -o $OUT/base.apk -I $SDK/platforms/android-37/android.jar \
  --manifest $APP/app/src/main/AndroidManifest.xml \
  --java $OUT/gen --min-sdk-version 24 --target-sdk-version 34 \
  --version-code 1 --version-name 1.0 $OUT/res.zip
find $APP/app/src/main/java $OUT/gen -name "*.java" > $OUT/sources.txt
javac -source 11 -target 11 -cp $SDK/platforms/android-37/android.jar -d $OUT/classes @$OUT/sources.txt
$BT/d8 --release --min-api 24 --output $OUT/dex $(find $OUT/classes -name "*.class")
cd $OUT && cp base.apk unsigned.apk && zip -q unsigned.apk -j dex/classes.dex
$BT/zipalign -f 4 unsigned.apk aligned.apk
if [ ! -f $APP/keystore.jks ]; then
  keytool -genkeypair -keystore $APP/keystore.jks -alias rickroot \
    -keyalg RSA -keysize 2048 -validity 3650 \
    -storepass rickroll -keypass rickroll \
    -dname "CN=RickRoot Prank, O=Lizi, C=BR" >/dev/null 2>&1
fi
$BT/apksigner sign --ks $APP/keystore.jks --ks-pass pass:rickroll --key-pass pass:rickroll \
  --out $APP/rickroot-prank-v1.0.apk aligned.apk
$BT/apksigner verify --print-certs $APP/rickroot-prank-v1.0.apk | head -3
$BT/aapt2 dump badging $APP/rickroot-prank-v1.0.apk | head -8
$BT/aapt2 dump permissions $APP/rickroot-prank-v1.0.apk || true
ls -lh $APP/rickroot-prank-v1.0.apk
sha256sum $APP/rickroot-prank-v1.0.apk
