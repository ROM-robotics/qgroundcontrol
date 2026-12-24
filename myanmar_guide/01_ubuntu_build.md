## $\color{red}{\text{QGC build ရန်}}$

### $\color{cyan}{\text{၁ ။ Docker image ကို build ပြီး QGC ကို build ချင်ရင်}}$

#### &nbsp;&nbsp;&nbsp;&nbsp;1 Auto build
```bash
cd ~/Desktop/Git/qgroundcontrol
# this may ubuntu 24
./deploy/docker/run-docker.sh ubuntu

# for ubuntu variant
#./deploy/docker/run-docker.sh ubuntu-2204
#./deploy/docker/run-docker.sh ubuntu-2604
```

#### &nbsp;&nbsp;&nbsp;&nbsp; 2 Manual build
```bash
cd ~/Desktop/Git/qgroundcontrol

# Ubuntu 24.04
docker build --target linux --file ./deploy/docker/Dockerfile \
  -t romrobotics/qgroundcontrol_builder:ubuntu24-v5.1.5 .

# Ubuntu 22.04
docker build --target linux --file ./deploy/docker/Dockerfile \
  --build-arg BASE_REF="ubuntu:22.04@sha256:4f838adc7181d9039ac795a7d0aba05a9bd9ecd480d294483169c5def983b64d" \
  --build-arg APT_EXTRA="gcc-12 g++-12" \
  --build-arg PIP_CMAKE="cmake>=3.25,<4" \
  --build-arg CC_PIN="gcc-12" \
  --build-arg CXX_PIN="g++-12" \
  -t romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 .

# Ubuntu 26.04
docker build --target linux --file ./deploy/docker/Dockerfile \
  --build-arg BASE_REF="ubuntu:26.04@sha256:f3d28607ddd78734bb7f71f117f3c6706c666b8b76cbff7c9ff6e5718d46ff64" \
  -t romrobotics/qgroundcontrol_builder:ubuntu26-v5.1.5 .
```

### $\color{cyan}{\text{၂ ။ Docker image ကို build မလုပ်ချင်ဘဲ romrobotics မှ docker pull ချင်ရင်}}$
#### &nbsp;&nbsp;&nbsp;&nbsp; ၂.၁ ။ pull image from romrobotics
```bash
cd ~/Desktop/Git/qgroundcontrol
docker pull romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5

#docker pull romrobotics/qgroundcontrol_builder:ubuntu24-v5.1.5
#docker pull romrobotics/qgroundcontrol_builder:ubuntu26-v5.1.5
```

### $\color{cyan}{\text{၃ ။ Container သုံးပြီး QGC build ကြမယ်။}}$
```bash
mkdir build
docker run --rm -v ${PWD}:/project/source -v ${PWD}/build:/project/build romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5

# docker run --rm -v ${PWD}:/project/source -v ${PWD}/build:/project/build romrobotics/qgroundcontrol_builder:ubuntu24-v5.1.5

# docker run --rm -v ${PWD}:/project/source -v ${PWD}/build:/project/build romrobotics/qgroundcontrol_builder:ubuntu26-v5.1.5
```

#### &nbsp;&nbsp;&nbsp;&nbsp; ၃.၁ AppImage build အတွက် FUSE

AppImage package build လုပ်ချင်လျှင် Docker container ကို `/dev/fuse` နဲ့ ချိတ်ပေးရမည်။
Manual `docker run` ထဲ အောက်ပါ flags များကို ထည့်ပါ။

```bash
docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5
```

Host Ubuntu တွင် `/dev/fuse` မရှိရင်:

```bash
sudo apt-get update
sudo apt-get install -y fuse3 libfuse2
sudo modprobe fuse
ls -l /dev/fuse
```

Docker Desktop/VM အခါ host kernel/VM အတွင်း FUSE module ကို ရနိုင်ရမည်။
`/dev/fuse` မပေးနိုင်လျှင် LinuxDeploy/AppImageTool လုပ်ဆောင်မှုသည် mount မရသောကြောင့် AppImage ဖန်တီးမရနိုင်ပါ။

အနားမဟုတ်သော solution:

- `./deploy/docker/run-docker.sh ubuntu-2204` ကို သုံးပါ။ Ubuntu 22 variant က `/dev/fuse` flags ကို အလိုအလျောက် ထည့်သည်။
- Manual Docker run တွင် အပေါ်ရှိ `--cap-add`、`--device`、`--security-opt` များကို မဖြစ်မနေ ထည့်ပါ။

#### &nbsp;&nbsp;&nbsp;&nbsp; ၃.၁ ။ daily build မဟုတ်ဘဲ release build လိုချင်ရင်
```bash

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -v "$PWD:/project/source" \
  -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ENABLE_VR=ON \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build --target all --parallel &&
  cmake --install /project/build --config Release &&
  cmake --build /project/build --target qgc-package'
```
`-DQGC_ENABLE_VR=OFF` ပေးလျှင် VR video bridge, VR toolbar UI နှင့် bundled
`meta-vr-qgcs` AppImage မပါဘဲ build လုပ်မည်။ Default သည် `ON` ဖြစ်သည်။
build ပြီး cache စစ်ရန်
```bash
grep '^QGC_STABLE_BUILD' build/CMakeCache.txt
```

### $\color{cyan}{\text{၄ ။ Build ပြီးရင် AppImage ရမှာလား}}$

ရပါသည်။

Native Ubuntu 22.04၊ 24.04 သို့မဟုတ် 26.04 Docker build အတွက် CMake ကို `cmake --install` လုပ်တဲ့အချိန်မှာ
AppImage ကို automatic ဖန်တီးပါသည်။

Build ပြီးရင် AppImage ဖိုင်ကို host ရဲ့ `build/` directory အောက်မှာ ရှာနိုင်သည်:

```bash
find build -type f -name '*.AppImage'
```

အမည်ကို ပုံမှန်အားဖြင့် အောက်ပါပုံစံဖြင့် ရှိသည်:

```text
build/QGroundControl-x86_64.AppImage
```
#### packaging အဆင်မပြေရင်
```
wget -L -O build/type2-runtime-x86_64 \
  https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64
chmod +x build/type2-runtime-x86_64

docker run --rm \
  --cap-add SYS_ADMIN --device /dev/fuse --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -v "$PWD:/project/source" -v "$PWD/build:/project/build" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc '/project/build/tools/appimagetool-x86_64.AppImage --runtime-file /project/build/type2-runtime-x86_64 --no-appstream /project/build/AppDir /project/build/QGroundControl-x86_64.AppImage'
```

### $\color{cyan}{\text{၄.၁ ။ QGroundControl Daily ပေါ်နေရင်}}$

Branch ကို `v5.1.5` ထဲချိန်ထားသော်လည်း window title အဖြစ် `QGroundControl Daily` ပေါ်နိုင်သည်။

`v5.1.5` tag ကို checkout လုပ်ထားခြင်းက stable build ဖြစ်ကြောင်း အလိုအလျောက် သတ်မှတ်မည်မဟုတ်ပါ။
QGC အတွင်း [QGC_STABLE_BUILD](/home/mr_robot/Desktop/Git/qgroundcontrol/cmake/CustomOptions.cmake:33) က `OFF` ဖြစ်လျှင်:

- Application name ကို `QGroundControl Daily` ဖြစ်အောင် compile မည်။
- [daily build settings space](/home/mr_robot/Desktop/Git/qgroundcontrol/src/QGCApplication.cc:87) ကို သုံးမည်။
- `CMakeCache.txt` တွင် `QGC_STABLE_BUILD:BOOL=OFF` ဖြစ်မည်။
- `git tag v5.1.5` ကို checkoutထားခြင်းတင်မဟုတ် stable build မဟုတ်သေးပါ။

Stable build လုပ်လိုပါက configure command တွင် ထည့်ရမည်:

```bash
-DQGC_STABLE_BUILD=ON
```

v5.1.5 Docker entrypoint များက native Ubuntu build တွင် `QGC_STABLE_BUILD=ON` ကို မထည့်ထားပါ။
ထို့ကြောင့် tag ချိန်ထားသော Docker build ကလည်း default အရ `OFF` ဖြစ်ပြီး `QGroundControl Daily` ဖြစ်နိုင်သည်။

Build cache တန်ဖိုးကို စစ်ရန်:

```bash
grep '^QGC_STABLE_BUILD' build/CMakeCache.txt
```

Stable build cache ၏ expected value:

```text
QGC_STABLE_BUILD:BOOL=ON
```

### $\color{cyan}{\text{၅ ။ macOS နှင့် iPad/iOS}}$

- macOS build ကို Docker မဟုတ်ဘဲ macOS ပေါ်က native build အနေနဲ့ လုပ်ရပါမယ်။ macOS၊ Xcode၊ CMake၊ Ninja၊ Qt Desktop component နှင့် repository အတွင်း dependency script လိုအပ်သည်။
- iPad/iOS build ကို iOS preset များပုံစံဖြင့် လုပ်နိုင်သော်လည်း အစဉ်အလာဖြင့် supported build မဟုတ်တော့သဖြင့် CI/build အဆင်ပြေလည်း မကောင်းမလှ ဖြစ်နိုင်ပါသည်။
- Linux/Windows Docker container မှ macOS `.dmg` သို့မဟုတ် iPad/iOS `.ipa/.app` ကို build မရပါ။ Apple SDK နှင့် Xcode မရှိသော environment မှအလုပ်မဖြစ်ပါ။
- iPad/iOS ကို macOS host ပေါ်တွင်သာ Xcode၊ Qt iOS component၊ Qt host tools နှင့် Apple signing setup ဖြင့် စမ်းသပ်နိုင်သည်။

### $\color{cyan}{\text{၆ ။ ပြသနာရှိရင်}}$
[ဒီကိုသွား](https://docs.qgroundcontrol.com/Stable_V5.1/en/qgc-dev-guide/getting_started/container.html)


### $\color{cyan}{\text{၇ ။ Ubuntu 22 Cache သိမ်းပြီး stable build မယ်}}$
```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/build_22"

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -v "$PWD:/project/source" \
  -v "$PWD/build_22:/project/build_22" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build_22 -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ENABLE_VR=OFF \
    -DCPM_SOURCE_CACHE=/project/cpm-cache \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build_22 --target all --parallel &&
  cmake --install /project/build_22 --config Release &&
  cmake --build /project/build_22 --target qgc-package'
```
with log, csv
```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/build_22"

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -v "$PWD:/project/source" \
  -v "$PWD/build_22:/project/build_22" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build_22 -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ENABLE_VR=OFF \
    -DQGC_ROM_DEBUG=ON \
    -DCPM_SOURCE_CACHE=/project/cpm-cache \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build_22 --target all --parallel &&
  cmake --install /project/build_22 --config Release &&
  cmake --build /project/build_22 --target qgc-package'
```

### $\color{cyan}{\text{၈ ။ Ubuntu 24 Cache သိမ်းပြီး stable build မယ်}}$
```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/build_24"

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -v "$PWD:/project/source" \
  -v "$PWD/build_24:/project/build_24" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu24-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build_24 -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ENABLE_VR=OFF \
    -DQGC_ROM_DEBUG=OFF \
    -DQGC_BYN_CSV_LOG=OFF \
    -DCPM_SOURCE_CACHE=/project/cpm-cache \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build_24 --target all --parallel &&
  cmake --install /project/build_24 --config Release &&
  cmake --build /project/build_24 --target qgc-package'

```


### $\color{cyan}{\text{၉ ။ Ubuntu 26 Cache သိမ်းပြီး stable build မယ်}}$
```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/build_26"

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -v "$PWD:/project/source" \
  -v "$PWD/build_26:/project/build_26" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu26-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build_26 -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ENABLE_VR=OFF \
    -DQGC_ROM_DEBUG=OFF \
    -DQGC_BYN_CSV_LOG=OFF \
    -DCPM_SOURCE_CACHE=/project/cpm-cache \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build_26 --target all --parallel &&
  cmake --install /project/build_26 --config Release &&
  cmake --build /project/build_26 --target qgc-package'

```

### $\color{cyan}{\text{၁၀ ။ Firmware (VSCode + Docker build/flash)}}$

MCU firmware project များအတွက် VSCode setup၊ `main.c`/project ဖွဲ့စည်းပုံ၊ Docker ဖြင့်
`.hex` build လုပ်ပြီး volume mount ဖြင့် ရယူခြင်းနှင့် serial port (`--device`) ကို
mount ပြီး flash လုပ်ခြင်းတို့ကို
[`15_firmware_vscode_docker.md`](./15_firmware_vscode_docker.md) တွင် အသေးစိတ် ကြည့်ပါ။
