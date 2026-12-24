# $\color{#00c853}{\text{Android APK build ရန်}}$

QGroundControl Android APK ကို Ubuntu/Linux Docker container အသုံးပြုပြီး build လို့ရပါသည်။

## $\color{red}{\text{၁ ။ Prerequisites}}$

- Docker
- Repository source code
- အင်တာနက်ချိတ်ဆက်မှု

Docker image နဲ့ container များကို create ပြီး APK ထုတ်ပေးသည်။

## $\color{red}{\text{၂ ။ Android Docker image build + APK build}}$

Repository root မှ လုပ်ပါ။

```bash
cd ~/Desktop/Git/qgroundcontrol
./deploy/docker/run-docker.sh android Release
```

`run-docker.sh` က Android builder Docker image ကို build ပြီး container အတွင်းက
`cmake`/`Ninja` ဖြင့် QGroundControl ကို APK အဖြစ် build ပါမယ်။

Debug build လိုချင်ရင်:

```bash
./deploy/docker/run-docker.sh android Debug
```

`run-docker.sh android` က Android builder image ကို build ထားပြီး APK ကို build ပါသည်။
ဒါပေမဲ့ v5.1.5 Docker entrypoint က `QGC_STABLE_BUILD=ON` ကို မထည့်ထားသောကြောင့်
default build အနေနဲ့ [daily build mode](/home/mr_robot/Desktop/Git/qgroundcontrol/cmake/CustomOptions.cmake:33) ဖြစ်နိုင်သည်။

## $\color{red}{\text{၃ ။ Manual Docker build}}$

Android builder image ကို ကိုယ်တိုင် build ချင်ရင်:

```bash
cd ~/Desktop/Git/qgroundcontrol
docker build --target android \
  --file deploy/docker/Dockerfile \
  -t romrobotics/qgroundcontrol_builder:android-v5.1.5 .
```

ပြီးလျှင် source နှင့် build directory ကို mount လုပ်ပြီး build ပါ။

```bash
mkdir -p build
docker run --rm \
  -e ANDROID_ABIS="arm64-v8a;armeabi-v7a" \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 Release
```

### $\color{cyan}{\text{၃.၁ Stable Android build}}$

Stable APK build လိုချင်ပါက CMake configure အတွင်း `QGC_STABLE_BUILD=ON` ကို ထည့်ရမည်။
`run-docker.sh android` command သည် entrypoint မှ stable flag ကို အလိုအလျောက် မထည့်သောကြောင့်
နောက်ဆုံး APK ရန် manual configure ကို သုံးသင့်သည်။

Existing Android Docker image သုံးပြီး stable ABI ၂ မျိုး APK configure/build:

```bash
docker run --rm \
  --entrypoint /bin/bash \
  -e ANDROID_ABIS="arm64-v8a;armeabi-v7a" \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    "$QT_ROOT_DIR_ARM64/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF &&
    cmake --build /project/build --target all --config Release --parallel
  '
```

Build cache ကို အဟောင်းမဟုတ်ကာ clean build လုပ်ရန် build directory ကို အရင်ပြောင်းပါ။

```bash
mv build build-daily-old
mkdir build
```

Stable cache စစ်ရန်:

```bash
grep '^QGC_STABLE_BUILD' build/CMakeCache.txt
```

အဖြေက အောက်ပါအတိုင်း ရှိရမည်:

```text
QGC_STABLE_BUILD:BOOL=ON
```

## $\color{red}{\text{၃.၂ Android build မအောင်မြင်လျှင်: GStreamer ကို manual ထည့်ရန်}}$

Configure အချိန်မှာ GStreamer download error ဖြစ်ပြီး `Couldn't resolve host name`၊
`All download URLs failed` ပြလာလျှင် Android SDK မဟုတ်ဘဲ network/DNS ကြောင့် GStreamer tarball
မရောက်တာ ဖြစ်နိုင်သည်။

ဒီ QGC tag က **GStreamer Android 1.28.4** tarball шаарддаг ။ Website တွင် latest version
`1.28.9` ပြသနေလည်း QGC build version နဲ့ မတူတာကို မသုံးပါနှင့်။

Browser မှ [Android Universal GStreamer 1.28.4 tarball](https://gstreamer.freedesktop.org/data/pkg/android/1.28.4/gstreamer-1.0-android-universal-1.28.4.tar.xz) ကို download လုပ်ပါ။

### $\color{cyan}{\text{ABI နှစ်မျိုးလုံး build မည်ဆိုလျှင် (အကြံပြု)}}$

Universal tarball ကို project ရဲ့ CPM cache အတိအကျနေရာသို့ ထည့်ပါ ။ CMake က tarball ကို version/checksum စစ်ပြီး
`arm64` နှင့် `armv7` အလိုက် SDK root ကို အလိုအလျောက်ရွေးမည်ဖြစ်သဖြင့် ဤနည်းတွင်
`GStreamer_ROOT_DIR` မသတ်မှတ်ပါနှင့်။

```bash
cd ~/Desktop/Git/qgroundcontrol
mkdir -p .cache/CPM/gstreamer-android
cp ~/Downloads/gstreamer-1.0-android-universal-1.28.4.tar.xz \
  .cache/CPM/gstreamer-android/gstreamer-android-1.28.4.tar.xz
```

ထို့နောက် clean build dir အသစ်သုံး၍ ABI နှစ်မျိုး configure/build ပြန်လုပ်ပါ:

```bash
mv build build-gstreamer-failed
mkdir build

docker run --rm \
  --entrypoint /bin/bash \
  -e ANDROID_ABIS="arm64-v8a;armeabi-v7a" \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    "$QT_ROOT_DIR_ARM64/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF &&
    cmake --build /project/build --target all --config Release --parallel
  '
```

### $\color{cyan}{\text{GStreamer ROOT DIR ကို သတ်မှတ်ပြီး ABI တစ်မျိုးတည်း build မည်ဆိုလျှင်}}$
Code: `GStreamer_ROOT_DIR`

ထုတ်ထားသော tarball ထဲမှ သက်ဆိုင်ရာ ABI folder (`arm64` သို့မဟုတ် `armv7`) ကို ရှာပါ။

- [gstreamer link ](https://gstreamer.freedesktop.org/data/pkg/android/1.28.4/)

`GStreamer_ROOT_DIR` က tarball file မဟုတ်ဘဲ `lib/`, `include/`, `share/` ပါဝင်သော ABI folder ကို ညွှန်ရမည်။
သတိပြုရန်: `romrobotics/qgroundcontrol_builder:android-v5.1.5` image တွင် Qt `arm64-v8a`
toolchain သာ ပါဝင်သည် ။ `GStreamer_ROOT_DIR` သတ်မှတ်ခြင်းက Qt toolchain ကို မထည့်ပေးပါ။
ထို့ကြောင့် `armeabi-v7a` အတွက် Qt `android_armv7` ကို သီးခြား install လုပ်ရမည်။

ဥပမာ `arm64-v8a` တစ်မျိုးတည်း:

```bash
cd ~/Desktop/Git/qgroundcontrol
mkdir -p .cache/manual-gstreamer-android-1.28.4
tar -xJf ~/Downloads/gstreamer-1.0-android-universal-1.28.4.tar.xz \
  -C .cache/manual-gstreamer-android-1.28.4

GST_ANDROID_ABI_DIR="$(find "$PWD/.cache/manual-gstreamer-android-1.28.4" \
  -type d -name arm64 -print -quit)"
test -n "$GST_ANDROID_ABI_DIR" || {
  echo "GStreamer arm64 directory not found after extraction." >&2
  exit 1
}
GST_ANDROID_ROOT="/project/source/$(realpath --relative-to="$PWD" "$GST_ANDROID_ABI_DIR")"
```

ပြီးလျှင် `ANDROID_ABIS` ကို `arm64-v8a` တစ်မျိုးတည်းထားပြီး configure command ထဲ
`-DGStreamer_ROOT_DIR="$GSTREAMER_ROOT"` ကို ထည့်ပါ:

```bash
docker run --rm \
  --entrypoint /bin/bash \
  -e ANDROID_ABIS="arm64-v8a" \
  -e GSTREAMER_ROOT="$GST_ANDROID_ROOT" \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    "$QT_ROOT_DIR_ARM64/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DGStreamer_ROOT_DIR="$GSTREAMER_ROOT" \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF &&
    cmake --build /project/build --target all --config Release --parallel
  '
```

`armeabi-v7a` အတွက် အောက်က command အပြည့်အစုံကို run ပါ ။ `armv7` SDK root ကို ရွေးပြီး
`build-armeabi-v7a-clean/` ဆိုတဲ့ အသစ် build directory သုံးသည် ။ ABI သို့မဟုတ် Qt toolchain ပြောင်းသည့်အခါ
CMake cache အဟောင်းတွင် ရှိသော `CMAKE_TOOLCHAIN_FILE` ကို ဆက်မသုံးစေရန် build directory အသစ်ကို
သုံးပါ ။ ပထမအကြိမ်တွင် Qt `android_armv7`
toolchain နှင့် လိုအပ်သော Qt modules များကို `.cache/qt-android/` အောက်သို့ download/install
လုပ်မည် ။ နောက်တစ်ကြိမ်တွင်လည်း cache ကို ပြန်သုံးနိုင်သည်။

```bash
cd ~/Desktop/Git/qgroundcontrol

GST_ANDROID_ABI_DIR="$(find "$PWD/.cache/manual-gstreamer-android-1.28.4" \
  -type d -name armv7 -print -quit)"
test -n "$GST_ANDROID_ABI_DIR" || {
  echo "GStreamer armv7 directory not found. Extract the Android Universal 1.28.4 tarball first." >&2
  exit 1
}
GST_ANDROID_ROOT="/project/source/$(realpath --relative-to="$PWD" "$GST_ANDROID_ABI_DIR")"

mkdir -p build-armeabi-v7a-clean
docker run --rm \
  --entrypoint /bin/bash \
  -e ANDROID_ABIS="armeabi-v7a" \
  -e GSTREAMER_ROOT="$GST_ANDROID_ROOT" \
  -v "$PWD:/project/source" \
  -v "$PWD/build-armeabi-v7a-clean:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    set -e
    /opt/qgc-venv/bin/python /project/source/tools/setup/install_qt.py install \
      --version "$QT_VERSION" \
      --host all_os \
      --target android \
      --arch android_armv7 \
      --outdir /project/source/.cache/qt-android \
      --modules "$QT_MODULES" &&
    QT_ROOT_DIR_ARMV7="/project/source/.cache/qt-android/$QT_VERSION/android_armv7" &&
    chmod u+x "$QT_ROOT_DIR_ARMV7/bin/qt-cmake" &&
    "$QT_ROOT_DIR_ARMV7/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DGStreamer_ROOT_DIR="$GSTREAMER_ROOT" \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF &&
    cmake --build /project/build --target all --config Release --parallel 2

    APK_SOURCE=/project/build/android-build/build/outputs/apk/release/android-build-release-unsigned.apk
    APK_OUTPUT=/project/build/QGroundControl-v5.1.5-armeabi-v7a-unsigned.apk
    test -f "$APK_SOURCE" || {
      echo "APK not found at: $APK_SOURCE" >&2
      exit 1
    }
    APK_ABIS="$(unzip -Z1 "$APK_SOURCE" | grep -oE "^lib/[^/]+" | cut -d/ -f2 | sort -u)"
    if [ "$APK_ABIS" != "armeabi-v7a" ]; then
      echo "Expected armeabi-v7a-only APK; found ABI(s): ${APK_ABIS:-none}" >&2
      exit 1
    fi
    cp "$APK_SOURCE" "$APK_OUTPUT"
    echo "Created ABI-verified APK: $APK_OUTPUT"
  '
```

APK ကို `build-armeabi-v7a-clean/QGroundControl-v5.1.5-armeabi-v7a-unsigned.apk` အဖြစ်
သိသာအောင် ကူးပေးပြီး၊ `armeabi-v7a` တစ်မျိုးတည်းပါကြောင်း စစ်ဆေးပေးသည် ။ Signing ပိတ်ထားသဖြင့်
unsigned APK ဖြစ်သည် ။ ABI နှစ်မျိုးလုံးကို build မည်ဆိုလျှင်
arm64 နှင့် armv7 Qt toolchain နှစ်ခုလုံးကို install လုပ်ထားရမည် ။ အပေါ်က dual-ABI command သည်
Qt armv7 toolchain ပါဝင်သော image သို့မဟုတ် Qt armv7 ကို install လုပ်ပြီးသား environment အတွက်သာ
အလုပ်လုပ်မည် ။ GStreamer အတွက်တော့ **CPM cache** နည်းလမ်းကို သုံးပါ။

## $\color{red}{\text{၄ ။ Build artifact}}$

### $\color{cyan}{\text{Android ABI များ}}$

Android ABI ဆိုတာ APK တစ်ခုက run ရမည့် CPU architecture ကို ရည်ရွယ်သည်။
QGroundControl code တွင် လက်ခံသော ABI ၄ မျိုး:

| ABI | CPU/Device အမျိုးအစား |
| --- | --- |
| `arm64-v8a` | ခေတ်သစ် 64-bit ARM phone/tablet များ |
| `armeabi-v7a` | 32-bit ARM phone/tablet အဟောင်းများ |
| `x86_64` | 64-bit x86 emulator/PC/tablet |
| `x86` | 32-bit x86 emulator/PC/tablet အဟောင်းများ |

Docker entrypoint ရဲ့ default ABI က `arm64-v8a` ဖြစ်သည်။

CI primary build ရဲ့ release APK များသည် `arm64-v8a;armeabi-v7a`၊ emulator build များသည်
`x86_64` ကို အသုံးပြုသည် ။ သို့သော် လက်ရှိ `android-v5.1.5` Docker image တွင် Qt arm64
toolchain သာပါ၍ အောက်ပါ dual-ABI command ကို တိုက်ရိုက် run လျှင် `armeabi-v7a` toolchain
မတွေ့သည့် error ဖြစ်မည် ။ ABI နှစ်မျိုးလုံး build လုပ်ရန် Qt armv7 ကို image ထဲတွင်ပါ ထည့်သွင်းထားရန်
လိုအပ်သည် ။ `armeabi-v7a` တစ်မျိုးတည်းအတွက် အပေါ်က command သည် Qt armv7 ကို cache ထဲ install လုပ်ပေးသည်။

Dual-ABI build တွင် Qt arm64 ကို primary toolchain အဖြစ်သုံးပြီး Qt armv7 install path ကို
`QT_PATH_ANDROID_ABI_armeabi-v7a` နှင့် `QT_ANDROID_PATH_CMAKE_DIR_armeabi-v7a` ဖြင့်
ထပ်ညွှန်ပေးရမည် ။ အောက်က command သည် Qt armv7 ကို cache ထဲ install လုပ်ပြီး နှစ်ခုစလုံးကို configure လုပ်သည်:

```bash
mkdir -p build-dual-abi
docker run --rm \
  --entrypoint /bin/bash \
  -e ANDROID_ABIS="arm64-v8a;armeabi-v7a" \
  -v "$PWD:/project/source" \
  -v "$PWD/build-dual-abi:/project/build" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    /opt/qgc-venv/bin/python /project/source/tools/setup/install_qt.py install \
      --version "$QT_VERSION" \
      --host all_os \
      --target android \
      --arch android_armv7 \
      --outdir /project/source/.cache/qt-android \
      --modules "$QT_MODULES" &&
    QT_ROOT_DIR_ARMV7="/project/source/.cache/qt-android/$QT_VERSION/android_armv7" &&
    chmod u+x "$QT_ROOT_DIR_ARMV7/bin/qt-cmake" &&
    "$QT_ROOT_DIR_ARM64/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DQT_PATH_ANDROID_ABI_armeabi-v7a="$QT_ROOT_DIR_ARMV7" \
      -DQT_ANDROID_PATH_CMAKE_DIR_armeabi-v7a="$QT_ROOT_DIR_ARMV7/lib/cmake" \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF &&
    cmake --build /project/build --target all --config Release --parallel
  '
```

ABI တစ်မျိုးတည်းသာ build ချင်ရင် `ANDROID_ABIS=arm64-v8a` သို့မဟုတ်
`ANDROID_ABIS=armeabi-v7a` ဟု သတ်မှတ်နိုင်သည်။

APK ဖိုင်များကို build output အောက်မှာ ရှာနိုင်သည်:

```bash
find build -type f -iname '*.apk'
```

APK ကို Android device ထည့်ပြီး တိုက်ရိုက် install လို့ရသလို Android Studio မှ
deployment လုပ်လို့လည်း ရနိုင်ပါသည်။

## $\color{red}{\text{၅ ။ ပြသနာရှိရင်}}$

- Docker image ကို ပြန် build ဖို့ `docker build --no-cache` ထည့်နိုင်သည်။
- Build directory အဟောင်းကြောင့် ပြသနာရှိရင် အရင် backup လုပ်ပြီး `build/` ကို ဖျက်၍ ပြန် build ပါ။
- Android APK တစ်ခုလုံးကို Linux host ဘက်ကနေ build လို့ရသည် ။ macOS/iOS build ကတော့ အောက်ပါ iPad guide ကို ကြည့်ပါ။


### $\color{cyan}{\text{၆ ။ android v8,v7 release build}}$
```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/.cache/qt-android" "$PWD/build-android-dual-abi"

docker run --rm \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -e ANDROID_ABIS="arm64-v8a;armeabi-v7a" \
  -v "$PWD:/project/source" \
  -v "$PWD/build-android-dual-abi:/project/build" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:android-v5.1.5 \
  -lc '
    set -e
    /opt/qgc-venv/bin/python /project/source/tools/setup/install_qt.py install \
      --version "$QT_VERSION" \
      --host all_os \
      --target android \
      --arch android_armv7 \
      --outdir /project/source/.cache/qt-android \
      --modules "$QT_MODULES"
    QT_ROOT_DIR_ARMV7="/project/source/.cache/qt-android/$QT_VERSION/android_armv7"
    chmod u+x "$QT_ROOT_DIR_ARMV7/bin/qt-cmake"

    "$QT_ROOT_DIR_ARM64/bin/qt-cmake" \
      -S /project/source \
      -B /project/build \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DQGC_STABLE_BUILD=ON \
      -DQGC_ENABLE_VR=OFF \
      -DCPM_SOURCE_CACHE=/project/cpm-cache \
      -DQT_PATH_ANDROID_ABI_armeabi-v7a="$QT_ROOT_DIR_ARMV7" \
      -DQT_ANDROID_PATH_CMAKE_DIR_armeabi-v7a="$QT_ROOT_DIR_ARMV7/lib/cmake" \
      -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python \
      -DQT_HOST_PATH="$QT_HOST_PATH" \
      -DQT_ANDROID_ABIS="$ANDROID_ABIS" \
      -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" \
      -DQT_ANDROID_SIGN_APK=OFF

    cmake --build /project/build --target all --config Release --parallel
  '
```