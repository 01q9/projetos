#!/bin/bash
set -euo pipefail
TC=~/workspace/dfroot-a06/toolchain
export JAVA_HOME=$TC/jdk21
export PATH=$JAVA_HOME/bin:$PATH
SDK=$TC/android-sdk
NDK=$SDK/ndk/28.2.13676358
BT=$SDK/build-tools/36.0.0
FORK=~/workspace/dfroot-a06/fork
OUT=~/workspace/dfroot-a06/out
rm -rf $OUT; mkdir -p $OUT/native $OUT/gen $OUT/classes $OUT/dex
# native
$SDK/cmake/3.31.6/bin/cmake -S $FORK/app/src/main/jni -B $OUT/native-build \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_LIBRARY_OUTPUT_DIRECTORY=$OUT/native >/dev/null
$SDK/cmake/3.31.6/bin/cmake --build $OUT/native-build -j4
ls -lh $OUT/native/
# resources
sed 's/<manifest /<manifest package="df.root" /' $FORK/app/src/main/AndroidManifest.xml > $OUT/AndroidManifest.xml
$BT/aapt2 compile --dir $FORK/app/src/main/res -o $OUT/res.zip
$BT/aapt2 link -o $OUT/base.apk -I $SDK/platforms/android-37/android.jar \
  --manifest $OUT/AndroidManifest.xml \
  --java $OUT/gen --min-sdk-version 31 --target-sdk-version 37 \
  --version-code 37 --version-name 1.19-a06diag $OUT/res.zip
# BuildConfig
mkdir -p $OUT/gen/df/root
cat > $OUT/gen/df/root/BuildConfig.java <<'EOF'
package df.root;
public final class BuildConfig {
  public static final boolean DEBUG = false;
  public static final String APPLICATION_ID = "df.root";
  public static final String BUILD_TYPE = "release";
  public static final int VERSION_CODE = 37;
  public static final String VERSION_NAME = "1.19-a06diag";
}
EOF
find $FORK/app/src/main/java $OUT/gen -name "*.java" > $OUT/sources.txt
javac -source 11 -target 11 -cp $SDK/platforms/android-37/android.jar -d $OUT/classes @$OUT/sources.txt
$BT/d8 --release --min-api 31 --output $OUT/dex $(find $OUT/classes -name "*.class")
# package
cd $OUT && cp base.apk unsigned.apk && zip -q unsigned.apk -j dex/classes.dex && mkdir -p lib/arm64-v8a && cp native/lib*.so lib/arm64-v8a/ && zip -q -0 unsigned.apk lib/arm64-v8a/*.so
$BT/zipalign -f 4 unsigned.apk aligned.apk
$BT/apksigner sign --ks $FORK/app/keystore.jks --ks-pass pass:dirtyfrag --key-pass pass:dirtyfrag --out ~/workspace/dfroot-a06/dirtyfrag-1.19-a06diag.apk aligned.apk
$BT/apksigner verify --print-certs ~/workspace/dfroot-a06/dirtyfrag-1.19-a06diag.apk | head -3
$BT/aapt2 dump badging ~/workspace/dfroot-a06/dirtyfrag-1.19-a06diag.apk | head -5
ls -lh ~/workspace/dfroot-a06/dirtyfrag-1.19-a06diag.apk
sha256sum ~/workspace/dfroot-a06/dirtyfrag-1.19-a06diag.apk
