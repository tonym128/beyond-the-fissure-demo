#!/usr/bin/env bash
# Builds the app, signed: for phones, tablets and TV boxes (Android 7 and later, 32 and 64 bit), or for the
# OUYA (Android 4.1). Two files, as neither Android takes the other's.
#
# usage: build_android.sh [ouya] [--replay] [--x86]
#        --replay  it plays the recorded run by itself (into .dev/android/)
#        --x86     also for a PC's virtual OUYA (into .dev/android/)
#
# Needs a JDK, and the Android SDK with build-tools, a platform and the NDK; ANDROID_HOME and JAVA_HOME say where.
# The OUYA's library needs NDK r23, the last that knows Android 4.1: OUYA_NDK, or .dev/android/android-ndk-r23c.
# Signed with a debug key unless BTF_KEYSTORE, BTF_KEYSTORE_PASS and BTF_KEY_ALIAS name another. Phones only
# upgrade an installed copy to one signed with the same key.
set -euo pipefail
cd "$(dirname "$0")/../.."
HERE=packaging/android
JDK="${JAVA_HOME:-$HOME/Android/jdk}"
SDK="${ANDROID_HOME:-$HOME/Android/Sdk}"
last() { ls -d "$@" 2>/dev/null | sort -V | tail -1; }
NDK="${ANDROID_NDK_HOME:-$(last "$SDK"/ndk/*)}"
BT="$(last "$SDK"/build-tools/*)"
JAR="$(last "$SDK"/platforms/*)/android.jar"
CXX="$(last "$NDK"/toolchains/llvm/prebuilt/*)/bin/clang++"
export JAVA_HOME="$JDK" PATH="$JDK/bin:$PATH"
VERSION="$(cat VERSION)"
IFS=. read -r A B C <<< "$VERSION"
WHAT=android; REPLAY=; X86=
for a in "$@"; do case "$a" in ouya) WHAT=ouya;; --replay) REPLAY=-replay;; --x86) X86=-x86;; *) echo "what is $a?" >&2; exit 2;; esac; done
if [ $WHAT = ouya ]; then
    LEAST=16; TARGET=16; ABIS=(armeabi-v7a:armv7a-linux-androideabi16); [ -n "$X86" ] && ABIS+=(x86:i686-linux-android16)
    CXX="$(last "${OUYA_NDK:-.dev/android/android-ndk-r23c}"/toolchains/llvm/prebuilt/*)/bin/clang++"
else
    LEAST=24; TARGET=36; ABIS=(arm64-v8a:aarch64-linux-android24 armeabi-v7a:armv7a-linux-androideabi24 x86_64:x86_64-linux-android24)
fi
OUT=.dev/android/build/$WHAT$REPLAY$X86; APK=dist/beyond-the-fissure-$WHAT.apk; MORE=()
[ -n "$REPLAY$X86" ] && APK=.dev/android/$WHAT$REPLAY$X86.apk
[ -n "$REPLAY" ] && MORE=(-DBTF_REPLAY -I.dev/consoles)

rm -rf "$OUT"; mkdir -p "$OUT"/{classes,dex,stage} dist
python3 tools/embed_data.py data "$OUT/data.cpp"
SRCS=("$HERE/jni/android_main.cpp" "$OUT/data.cpp" src/engine/{video,resource,vm,sound,game_data_rom}.cpp src/hal/{display,storage}.cpp)
jobs=()
for abi in "${ABIS[@]}"; do
    mkdir -p "$OUT/stage/lib/${abi%%:*}"
    "$CXX" --target="${abi#*:}" -std=c++11 -O2 -Wall -fPIC -shared -static-libstdc++ -s -Wl,-z,max-page-size=16384 -DBTF_EMBED_DATA -Iinclude -Isrc \
        "${MORE[@]}" "${SRCS[@]}" -llog -o "$OUT/stage/lib/${abi%%:*}/libfissure.so" & jobs+=($!)
done
for j in "${jobs[@]}"; do wait "$j"; done

"$JDK/bin/javac" -Xlint:-options --release 11 -classpath "$JAR" -d "$OUT/classes" "$HERE"/src/com/beyondthefissure/game/*.java
"$BT/d8" --release --min-api $LEAST --lib "$JAR" --output "$OUT/stage" "$OUT"/classes/com/beyondthefissure/game/*.class
"$BT/aapt2" compile --dir "$HERE/res" -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/base.apk" -I "$JAR" --manifest "$HERE/AndroidManifest.xml" --min-sdk-version $LEAST --target-sdk-version $TARGET \
    --version-code $((A * 10000 + B * 100 + C)) --version-name "$VERSION" "$OUT/res.zip"
(cd "$OUT/stage" && zip -q -X ../base.apk classes.dex && zip -q -X -0 -r ../base.apk lib)
"$BT/zipalign" -f -P 16 4 "$OUT/base.apk" "$OUT/aligned.apk"

KEY="${BTF_KEYSTORE:-$HOME/.android/debug.keystore}"; PASS="${BTF_KEYSTORE_PASS:-android}"
"$BT/apksigner" sign --ks "$KEY" --ks-key-alias "${BTF_KEY_ALIAS:-androiddebugkey}" --ks-pass "pass:$PASS" --key-pass "pass:$PASS" --out "$APK" "$OUT/aligned.apk"
rm -f "$APK.idsig"
"$BT/apksigner" verify "$APK"
ls -l "$APK"
