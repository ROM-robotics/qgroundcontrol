# $\color{#00c853}{\text{Meta VR (Meta Quest + QGroundControl) Setup နှင့် အသုံးပြုပုံ}}$

ဤလမ်းညွှန်သည် **တကယ့်ဟာ့ဒ်ဝဲ** (real vehicle/autopilot) အတွက် Meta Quest VR ကို
QGroundControl (QGC) နှင့် ချိတ်ဆက်အသုံးပြုပုံကို ရှင်းပြသည်။ SITL၊ Gazebo၊ MuJoCo
ဆင်းမ်မြူလေးတာ လမ်းကြောင်း မပါဝင်ပါ။

## $\color{red}{\text{၁။ စနစ်ဖွဲ့စည်းပုံ}}$

```text
[Vehicle/Autopilot] --MAVLink--> [QGC (GCS PC)] --MAVLink Forward--> [meta-vr-qgcs]
        |                               |                                     |
        |                   Analog/Digital receiver /                     |
        |                   UVC (/dev/video*) / RTSP / UDP                |
        |                               |                                     |
        |                  QGC active Video View frame                     |
        |                               +-- shared memory ring buffer ------+
        |                                                                     |
        +------------------ (optional Direct stream mode) -------------------+
                                                                              |
                                                                        [WiVRn Server]
                                                                              |
                                                                       [Meta Quest]
```

အဓိက process နှစ်ခု သီးခြားလည်ပတ်သည်:

| Process | တည်နေရာ | တာဝန် |
|---|---|---|
| QGroundControl | `qgroundcontrol_22` | ယာဉ်နှင့် MAVLink ချိတ်ဆက်ခြင်း၊ mission/parameter UI၊ Video View ဖရိမ်များ ထိန်းချုပ်ခြင်း၊ VR toolbar ခလုတ်နှင့် bridge |
| `meta-vr-qgcs` | `meta_vr_qgcs` | OpenXR (WiVRn) မှတဆင့် Quest ပေါ်တွင် QGC Video View သို့မဟုတ် direct stream ဗီဒီယိုနှင့် telemetry HUD ပြသခြင်း |

QGC နှင့် VR app ကြား ဆက်သွယ်မှုလမ်းကြောင်းများ:

- **Telemetry**: QGC ၏ MAVLink forwarding link မှ UDP ဖြင့် `meta-vr-qgcs` သို့
- **Video (default — QGC Video View)**: QGC က analog/digital receiver၊ UVC
  (`/dev/video9` အပါအဝင်)၊ RTSP သို့မဟုတ် UDP receiver မှ ရသော active Video View
  ဖရိမ်များကို shared-memory ring buffer ထဲသို့ ရေးပြီး `meta-vr-qgcs` က ဖတ်သည်။
  Device/stream ကို နှစ်ခါဖွင့်ရန် မလိုပါ။
- **Video (optional — Direct stream)**: `meta-vr-qgcs` ကိုယ်တိုင် RTSP/UDP stream ကို
  GStreamer ဖြင့် လက်ခံပြီး OpenXR video quad ပေါ်တွင် ပြသည်။
- **Control**: local Unix socket (`status`၊ `start`၊ `stop`၊ `recenter`၊ `quit`) နှင့်
  `--qgc-managed` JSON status lines

> **မှတ်ချက်:** လက်ရှိ milestone တွင် VR မှ ယာဉ်သို့ ထိန်းချုပ်မှု (`MANUAL_CONTROL`)
> မပို့သေးပါ။ Quest controller input ကို ဖတ်ပြီး HUD တွင်သာ ပြသထားသည်။ Telemetry နှင့်
> Video ကြည့်ရုံသာ ဖြစ်သည်။

## $\color{red}{\text{၂။ လိုအပ်သော ပစ္စည်းများနှင့် ကြိုတင်လိုအပ်ချက်များ}}$

### $\color{cyan}{\text{၂.၁။ Hardware / Network}}$

- Meta Quest headset (Quest Touch controller ပါ)
- GCS PC — Ubuntu 22.04/24.04 (X11 သို့မဟုတ် XWayland ရှိရမည်၊ `DISPLAY` လိုအပ်သည်)
- Wi-Fi/router — PC နှင့် Quest တူညီသော local network တွင်ရှိရမည်
- Real autopilot/vehicle — QGC နှင့် ချိတ်ဆက်ထားရမည်
- Camera/video source — QGC ၏ Video View တွင် ပြသနိုင်သော analog/digital receiver၊
  UVC device (ဥပမာ `/dev/video9` fake source)၊ RTSP သို့မဟုတ် UDP H.264/H.265 stream
  တစ်ခုခု ရှိရမည်

### $\color{cyan}{\text{၂.၂။ Software}}$

- **WiVRn** — host တွင် တပ်ဆင်ပြီး Quest ဘက်တွင် client app တပ်ဆင်ထားရမည်။
  WiVRn သည် `meta-vr-qgcs` AppImage ထဲတွင် မပါဝင်ပါ။ QGC ၏ **Start VR** က
  WiVRn server မလည်ပတ်သေးလျှင် Flatpak (`io.github.wivrn.wivrn`) သို့မဟုတ်
  native `wivrn-server` ကို အလိုအလျောက် စတင်ပေးနိုင်သည်။
- **OpenXR loader/runtime manifest** — host ၏ active runtime သည် WiVRn ဖြစ်ရမည်
  (`~/.config/openxr/1/active_runtime.json`)။
- **meta-vr-qgcs** — submodule `myanmar_developer/meta_vr_qgcs` ထဲက AppImage
  (QGC CMake က build/install ထဲ ထည့်သုံးပေးမည်)
- **QGroundControl** — ဤ repository ၏ VR bridge (`src/VRBridge/`) ပါသော build

## $\color{red}{\text{၃။ meta-vr-qgcs Build ခြင်း}}$

### $\color{cyan}{\text{၃.၁။ Ubuntu dependencies}}$

```bash
sudo apt install build-essential cmake pkg-config \
    libopenxr-dev libyaml-cpp-dev \
    libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
    gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly \
    gstreamer1.0-libav \
    libgl1-mesa-dev libx11-dev
```

### $\color{cyan}{\text{၃.၂။ Native build နှင့် test}}$

```bash
cd /home/mr_robot/Desktop/Git/meta_vr_qgcs
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

အောင်မြင်လျှင် binary သည် `build/meta-vr-qgcs` တွင် ရှိမည်။ Unit test ၈ ခု
(`ConfigTest`၊ `StatusTest`၊ `ControlServerTest`၊ `MavlinkReceiverTest`၊
`HudRendererTest`၊ `VideoPipelineTest`၊ `OverlayRendererTest`၊
`SharedMemoryVideoTest`) pass ဖြစ်ရမည်။

### $\color{cyan}{\text{၃.၃။ Docker / AppImage (option)}}$

`meta_vr_qgcs` repository ထဲတွင် AppImage ထုတ်ရန် Docker build လုပ်နိုင်သည်:

```bash
cd /home/mr_robot/Desktop/Git/meta_vr_qgcs
./tools/build-in-docker.sh
# output: dist/meta-vr-qgcs-0.1.0-x86_64.AppImage
chmod +x dist/meta-vr-qgcs-0.1.0-x86_64.AppImage
./dist/meta-vr-qgcs-0.1.0-x86_64.AppImage --help
```

AppImage ကို QGC dialog ၏ **Executable** field တွင် တိုက်ရိုက်ထည့်၍ run နိုင်သည်။
WiVRn/GPU driver တို့ကို host မှာပင် အသုံးပြုမည်။

ဤ repository တွင် `myanmar_developer/meta_vr_qgcs` ကို submodule အဖြစ်
ထည့်ထားပြီး `dist/meta-vr-qgcs-*.AppImage` ကို QGC CMake က
`${CMAKE_BINARY_DIR}/meta-vr-qgcs.AppImage` သို့ copy လုပ်ကာ install လုပ်ရင်
`usr/bin/meta-vr-qgcs.AppImage` အဖြစ် ထည့်သွင်းပေးမည်။ QGC dialog ၏
**Executable** default သည် ထို bundled AppImage ကို ဦးစားပေးရှာဖွေမည်။

## $\color{red}{\text{၄။ WiVRn နှင့် Meta Quest ပြင်ဆင်ခြင်း}}$

1. Host PC တွင် WiVRn ကို တပ်ဆင်ပါ။ QGC dialog ရဲ့ **Auto-start WiVRn server
   if not running** (default checked) ကို ဖွင့်ထားလျှင် **Start VR** နှိပ်သည့်အခါ
   WiVRn server မလည်ပတ်သေးကြောင်း စစ်ဆေးပြီး Flatpak သို့မဟုတ် native
   `wivrn-server` ကို `--early-active-runtime` ဖြင့် စတင်ပေးမည်။ ကိုယ်တိုင်
   dashboard ဖွင့်ချင်လျှင် `flatpak run io.github.wivrn.wivrn` ကိုလည်း
   အရင်ဖွင့်ထားနိုင်သည်။
2. Quest ဘက်တွင် WiVRn client app ကို ဖွင့်ပြီး host ကို ရွေးချယ် connect လုပ်ပါ။
3. Firewall ရှိလျှင် WiVRn အတွက် port များဖွင့်ပါ:
   - `5353/UDP` (Avahi/mDNS)
   - `9757/UDP+TCP` (WiVRn)
4. Host ၏ active OpenXR runtime ကို စစ်ပါ:

```bash
cat ~/.config/openxr/1/active_runtime.json
```

WiVRn ကို ညွှန်းထားပြီး `XR_RUNTIME_JSON` ကို အခြား runtime မဟုတ်သည့်နေရာသို့
မသတ်မှတ်ထားကြောင်း စစ်ပါ။ WiVRn မချိတ်ဆက်ရသေးဘဲ `meta-vr-qgcs` ကို စတင်လျှင်
app သည် `waiting-runtime` state တွင် ၂ စက္ကန့်တစ်ကြိမ် ပြန်လည်ကြိုးစားနေမည်။

## $\color{red}{\text{၅။ QGroundControl Build ခြင်း}}$

ဤ repository (`qgroundcontrol_22`) တွင် VR toolbar indicator/dialog နှင့်
`VRBridgeController` ပါပြီးဖြစ်သည်။ CMake option `QGC_ENABLE_VR` ဖြင့်
VR ပါ/မပါ ရွေးချယ်နိုင်သည်-

- VR ပါ build: `-DQGC_ENABLE_VR=ON` (default)
- VR မပါ build: `-DQGC_ENABLE_VR=OFF` — VR video bridge, VR toolbar UI နှင့်
  bundled `meta-vr-qgcs` AppImage မပါဝင်ပါ။

Docker run အသုံးပြုရာတွင် `qt-cmake` command ထဲက `-DQGC_ENABLE_VR=...` ကို
ပြောင်းပေးပါ။ ပုံမှန် QGC build workflow အတိုင်း build လုပ်ပါ
(ဥပမာ Docker/local build လုပ်နည်းများအတွက်
[01_ubuntu_build.md](./01_ubuntu_build.md) ကို ကြည့်ပါ)။

ဤ environment တွင် build dir ပြီးသားရှိသည့်အတွက် Docker builder image ဖြင့် incremental
rebuild လုပ်ရန်:

```bash
cd /home/mr_robot/Desktop/Git/qgroundcontrol_22
docker run --rm \
  -v "$PWD":/project/source \
  -v "$PWD/build":/project/build \
  -v "$PWD/.cache/CPM":/project/cpm-cache \
  -w /project/build --entrypoint bash \
  romrobotics/qgroundcontrol_builder:ubuntu24-v5.1.5 \
  -c 'export PATH=/opt/qgc-venv/bin:$PATH; ninja -j$(nproc) QGroundControl'
```

ဤ repository ရဲ့ `build/Debug/QGroundControl` ထွက်လာပါမည်။ Build ပြီးသော binary
ကို run ပါ။ CMake configure လုပ်ချိန်တွင် submodule
`myanmar_developer/meta_vr_qgcs/dist/meta-vr-qgcs-*.AppImage` ကို
`${CMAKE_BINARY_DIR}/meta-vr-qgcs.AppImage` သို့ copy လုပ်ပေးမည်ဖြစ်ပြီး
install လုပ်သည့်အခါ `usr/bin/meta-vr-qgcs.AppImage` အဖြစ် ပါဝင်မည်။

## $\color{red}{\text{၆။ QGC MAVLink Forwarding ပြင်ဆင်ခြင်း}}$

`meta-vr-qgcs` သည် QGC ထံမှ ထပ်ဆင့်ပို့သော MAVLink telemetry ကို UDP ဖြင့်
လက်ခံသည်။ QGC ဘက် setting:

1. **Application Settings → MAVLink** ကို ဖွင့်ပါ။
2. **Forward all MAVLink messages to an external address** ကို enable လုပ်ပါ။
3. **Host name** ကို `localhost:14445` (default) သို့မဟုတ် `127.0.0.1:14551`
   စသဖြင့် `HOST:PORT` ပုံစံ သတ်မှတ်ပါ။

QGC ၏ **VR** dialog မှ **Start VR** နှိပ်သောအခါ plugin သည်:

- `forwardMavlink` fact ကို အလိုအလျောက် enable ပေးသည်။
- `forwardMavlinkHostName` ကိုဖတ်ပြီး port ကို ရှာသည်။ host/port မမှန်လျှင်
  `127.0.0.1:14551` သို့ ပြင်ပေးသည်။
- Loopback host (`localhost`၊ `127.0.0.1`) ဖြစ်လျှင် VR app ကို
  `--mavlink-listen 127.0.0.1:<port>` ဖြင့် စတင်သည်။ အခြား host ဖြစ်လျှင်
  `0.0.0.0:<port>` ဖြင့် နားထောင်ပြီး dialog တွင် warning ပြသည်။
- Forward host သည် local PC မဟုတ်ပါက telemetry သည် VR app ဆီ တိုက်ရိုက်မရောက်နိုင်သဖြင့်
  dialog ၏ warning ကို ဖတ်ပြီး host ကို loopback ပြောင်းပါ။

> **မှတ်ချက်:** Forwarding setting ကို QGC က restart လိုအပ်သည်ဟု ပြသော်လည်း
> plugin က fact ကို enable လုပ်ပြီး QGC ၏ auto-connect link timer က forwarding link
> ကို ဖန်တီးပေးသည်။ Telemetry မရသေးလျှင် QGC ကို restart လုပ်ပြီး ပြန်စမ်းပါ။

## $\color{red}{\text{၇။ Video Stream ပြင်ဆင်ခြင်း}}$

QGC dialog တွင် **Video source** ရွေးစရာ နှစ်မျိုးရှိသည်:

1. **QGC Video View** (default) — QGC ၏ active Video View ဖရိမ်များကို shared
   memory မှတဆင့် VR ဆီ mirror လုပ်သည်။
2. **Direct stream (URI / pipeline)** — `meta-vr-qgcs` ကိုယ်တိုင် GStreamer ဖြင့်
   RTSP/UDP stream ကို လက်ခံသည်။

### $\color{cyan}{\text{၇.၁။ QGC Video View (default — shared memory mirror)}}$

ဤ mode တွင် QGC သည် active Video View ၏ `QVideoSink` ဖရိမ်များကို `/dev/shm`
အောက်ရှိ 3-slot shared-memory ring buffer ထဲသို့ ရေးပြီး `meta-vr-qgcs` က map
လုပ်ကာ OpenXR video quad ပေါ်တွင် ပြသည်။ ထို့ကြောင့်:

- Analog/digital receiver များမှ ရသော Video View ဖရိမ်များကို VR တွင် မြင်ရသည်။
- `/dev/video9` ကဲ့သို့ fake UVC device ကို QGC က တစ်ခုတည်းဖွင့်ပြီး VR က
  ဖရိမ်ကိုသာ mirror လုပ်သဖြင့် device busy/conflict မဖြစ်ပါ။
- QGC မှာ video source (UVC/RTSP/UDP) ပြောင်းလိုက်တာနှင့် VR ကလည်း active
  Video View အတိုင်း အလိုအလျောက် လိုက်ပြောင်းသည်။
- `meta-vr-qgcs` သည် source resolution ကို profile ၏ `video.width` ×
  `video.height` (default `1280x720`) သို့ scale လုပ်ပြီး swapchain ထဲ တင်သည်။
- Dialog ၏ `Video URI` နှင့် `Video pipeline` field များသည် ဤ mode တွင်
  disable ဖြစ်ပြီး shared-memory path ကို အောက်တွင် ပြသည်။

QGC က companion ကို စတင်သောအခါ အောက်ပါ option များကို အလိုအလျောက် ပေးသည်:

```text
--video-source qgc --video-shm /dev/shm/qgc-vr-video-<uid>-<pid>.shm
```

Shared-memory layout (version 1):

- 4096-byte header + 3 slots (တစ် slot လျှင် 4096×4096×4 bytes capacity;
  file သည် sparse ဖြစ်သဖြင့် ဖရိမ်အရွယ်အစားထက် ပိုသော မလိုအပ်သည့် memory
  မတဲ့ပါ)။
- Header တွင် magic `0x51475652` (`QGVR`), version, slot count, latest slot/sequence,
  pixel format (RGBA8888) ပါသည်။
- Slot တစ်ခုစီတွင် `sequence`, `width`, `height`, `stride`, `pixelFormat`,
  `timestampNs` ပါသည်။ Reader က copy မလုပ်မီနှင့် ပြီးနောက် `sequence` ကို
  စစ်ပြီး slot အလွန်တူနေလျှင် ဖရိမ်ကို ပယ်ကာ နောက်တစ်ကြိမ် ပြန်ယူသည်။
- 4096-byte header ထဲတွင် optional overlay extension (offset 512, magic `OVLY`)
  ပါသည်။ QGC က BYN Catch ၏ detection boxes (normalized x/y/w/h), tracked box,
  frame sequence နှင့် running/tracking flags ကို seqlock ဖြင့် ရေးသည်။
- Offset 3072 ရှိ trigger mailbox (magic `TRGV`) ကို VR app က controller trigger
  ရွေးချယ်မှုရေးပြီး QGC က 20 ms တစ်ကြိမ် ဖတ်ကာ `BynCatchStatus.beginTracking()`
  ခေါ်သည်။ Version-1 video-only peer များနှင့် backward compatible ဖြစ်သည်။
- VR တွင် default အနေဖြင့် video နှင့် boxes များကို **fullscreen** (head-locked
  `VIEW` space, `xr.video_fullscreen: true`, `xr.video_fullscreen_fov_deg: 100`)
  ဖြင့် ပြသည်။ Box ပေါ်သို့ controller aim ray ချိန်ပြီး **trigger** နှိပ်လျှင်
  ထို box ကို ရွေးချယ်ကာ tracker စတင်သည် (hover box ကို အဝါ၊ tracked box ကို
  အနီ၊ detection boxes ကို အစိမ်းဖြင့် ပြသည်)။
- Frame ပြောင်းလဲခြင်း/orientation normalization နှင့် shared-memory copy ကို
  QGC worker thread က လုပ်သဖြင့် GUI thread မနှောင့်နှေးပါ။
- ဖရိမ်မဝင်သေးလျှင် dialog တွင် `waiting for QGC frames`၊ ရလာလျှင်
  `live <width>x<height> (QGC)` ဟု ပြသည်။ OpenXR runtime/headset ကို
  စောင့်နေချိန်တွင်လည်း shared-memory header ကို တိုက်ရိုက်စစ်ပြီး
  `live WxH (QGC)` ကို ချက်ချင်းပြသည်။
- Quest/headset မချိတ်ရသေးလျှင် companion ၏ state သည်
  `starting — Waiting for OpenXR runtime/headset` ဖြစ်နိုင်သည်။ WiVRn
  client မှ host ကို connect လုပ်ပြီးမှ OpenXR session စတင်ပြီး VR quad
  ပေါ်တွင် ဗီဒီယိုပြမည်။

### $\color{cyan}{\text{၇.၂။ Direct stream — RTSP / UDP (GStreamer)}}$

`Video source` တွင် **Direct stream (URI / pipeline)** ကို ရွေးပါ။ ထိုအခါ
`meta-vr-qgcs` ကိုယ်တိုင် GStreamer ဖြင့် decode လုပ်သည်။ Resolution order:

1. **Video pipeline** field — GStreamer source/decode prefix
2. **Video URI** field — ဥပမာ `rtsp://192.168.1.50:8554/main`
3. နှစ်ခုလုံး ဗလာဖြစ်လျှင် QGC ၏ **Video Settings → RTSP URL**

RTSP URL ကို `uridecodebin uri="..."` အဖြစ် အလိုအလျောက် ထည့်ပြီး
`videoscale ! videoconvert ! video/x-raw,format=RGBA,width=1280,height=720 !
appsink` ကို ဆက်ပေးသည်။

UDP H.264/H.265 stream အတွက် pipeline prefix ကို ပေးရာတွင် **နောက်ဆုံး
`appsink` မထည့်ရပါ**။ ဥပမာ H.264 RTP:

```text
udpsrc port=5600 caps="application/x-rtp,media=video,encoding-name=H264,payload=96" ! rtph264depay ! h264parse ! avdec_h264
```

H.265 အတွက် `rtph265depay ! h265parse ! avdec_h265` ကို သုံးပါ။

### $\color{cyan}{\text{၇.၃။ ဗီဒီယို resolution/aspect}}$

Profile (`meta_vr_qgcs/profiles/app.yaml`) တွင် ဗီဒီယို swapchain resolution ကို
သတ်မှတ်ထားသည် (default `1280x720`):

```yaml
video:
  enabled: true
  source: stream        # stream = GStreamer, qgc = QGC shared memory
  shm_path: ""
  uri: ""
  pipeline: ""
  width: 1280
  height: 720
```

နည်းလမ်းနှစ်မျိုးလုံးတွင် frame ကို ဤ resolution သို့ scale လုပ်ပေးသည်။
Aspect ratio ကွဲပြားသော ကင်မရာဖြစ်လျှင် profile ထဲတွင် `width`/`height` ကို
ပြင်ပါ။ Direct stream ကို PC ပေါ်တွင် အရင်စမ်းလိုလျှင်:

```bash
gst-launch-1.0 rtspsrc location=rtsp://192.168.1.50:8554/main latency=100 \
  ! decodebin ! videoconvert ! autovideosink
```

## $\color{red}{\text{၈။ QGC VR Button/Dialog အသုံးပြုပုံ}}$

1. QGC ကို run ပြီး ယာဉ်နှင့် ချိတ်ဆက်ပါ။
2. **Fly View** toolbar ပေါ်ရှိ **VR** indicator ကို နှိပ်ပါ။
3. `Meta VR QGC Bridge` dialog ပေါ်လာမည်။ Field များကို စစ်ဆေး/ပြင်ပါ:

| Field | အဓိပ္ပါယ် |
|---|---|
| `Executable` | `meta-vr-qgcs` AppImage/binary path (default: `META_VR_QGCS_BIN` → PATH → bundled `meta-vr-qgcs.AppImage` → source/submodule build) |
| `Profile (optional)` | YAML profile path (default: executable အနီးရှိ `../profiles/app.yaml` သို့မဟုတ် `META_VR_QGC_PROFILE`) |
| `Video source` | `QGC Video View` (default — QGC Video View ကို shared memory ဖြင့် mirror) သို့မဟုတ် `Direct stream (URI / pipeline)` |
| `Video URI` | Direct stream mode အတွက် RTSP URL (QGC Video View mode တွင် disable) |
| `Video pipeline` | Direct stream mode အတွက် GStreamer source/decode prefix (QGC Video View mode တွင် disable) |
| `Auto-start WiVRn server if not running` | Default checked; `Start VR` ချိန်တွင် WiVRn server မလည်ပတ်သေးလျှင် Flatpak/native server ကို စတင်မည် |

4. **Start VR** ကို နှိပ်ပါ။ Plugin သည် လိုအပ်လျှင် WiVRn server ကို
   auto-start လုပ်ပြီး `meta-vr-qgcs --qgc-managed ...` ကို `QProcess` ဖြင့်
   စတင်ကာ control socket ဖြင့် ချိတ်ဆက်သည်။ AppImage ဖြစ်လျှင်
   `APPIMAGE_EXTRACT_AND_RUN=1` ကို အလိုအလျောက် သတ်မှတ်ပေးသဖြင့် FUSE
   mount မရနိုင်သော session များတွင်လည်း စတင်နိုင်သည်။
   `QGC Video View` mode တွင် shared-memory file ကို process မစတင်မီ ဖန်တီးပြီး
   QGC ပိတ်ချိန်/companion ရပ်ချိန်တွင် ရှင်းလင်းပေးသည်။
5. Status ကို dialog တွင် ကြည့်ပါ:
   - `Status` — အတိုချုပ် (VR Running / VR Waiting / VR Starting / VR Stopped / VR Error / VR Off)
   - `State` — app ၏ current state နှင့် message
   - `Runtime` — OpenXR runtime / system / session state
   - `WiVRn` — Running / Starting WiVRn server (Flatpak) / Not found / Auto-start disabled
   - `MAVLink` — Link age (ms) သို့မဟုတ် `No telemetry`
   - `Video` — `live WxH (QGC)` (QGC mirror)၊ `live WxH` (direct stream)၊ waiting / error
   - `FPS` — VR loop FPS / video FPS
6. Quest ကို ဆောင်းထားလျှင်:
   - ရှေ့တွင် **world-locked video quad** (ဗီဒီယို) ပေါ်မည်
   - Default အနေဖြင့် HUD စာသားများကို ပိတ်ထားသဖြင့် ဗီဒီယိုသပ်သပ်ရပ်ရပ်သာ ပေါ်မည်။
     Telemetry HUD ပြန်ပြချင်လျှင် profile (`profiles/app.yaml`) ထဲတွင်
     `hud.enabled: true` သတ်မှတ်ပါ (သို့မဟုတ် `--no-hud` မပေးဘဲ သီးသန့်
     profile သုံးပါ)။
7. Button များ:

| Button | လုပ်ဆောင်ချက် |
|---|---|
| `Start VR` | Process မရှိလျှင် စတင်၊ session ရပ်ထားလျှင် `start` ပို့ |
| `Stop VR` | OpenXR session ရပ် (process ကို မသတ်ဘဲ ဆက်ထားသည်) |
| `Recenter` | Video quad ကို လက်ရှိဦးခေါင်း yaw ရှေ့တွင် ပြန်နေရာချ |
| `Refresh` | Control socket မှ status အသစ်တောင်း |
| `Close` | Dialog ပိတ် (VR session ကို မရပ်ပါ) |

Toolbar VR indicator အရောင်:

| အရောင် | အခြေအနေ |
|---|---|
| အမီးခိုး | Process မလည်ပတ် / VR Off |
| အစိမ်း | `running` — VR session လည်ပတ်နေ |
| လိမ္မော် | `starting`၊ `starting-session`၊ `waiting-runtime`၊ `stopping` |
| အဝါ | `stopped` — process ရှိသော်လည်း session ရပ်ထား |
| အနီ | `error` |

QGC ပိတ်သောအခါ plugin သည် helper process ကို `quit` ပို့ပြီး မရလျှင် terminate/kill
လုပ်ပေးသည်။

## $\color{red}{\text{၉။ Standalone (QGC မပါဘဲ) Run ခြင်း}}$

QGC dialog မသုံးဘဲ command line မှ တိုက်ရိုက် run လိုလျှင်:

```bash
cd /home/mr_robot/Desktop/Git/meta_vr_qgcs
./build/meta-vr-qgcs \
  --mavlink-listen 127.0.0.1:14445 \
  --video-uri rtsp://192.168.1.50:8554/main
```

QGC ၏ active Video View (ဥပမာ `/dev/video9` UVC သို့မဟုတ် analog/digital
receiver stream) ကို shared memory မှတဆင့် ယူလိုလျှင်:

```bash
./build/meta-vr-qgcs \
  --video-source qgc \
  --video-shm /dev/shm/qgc-vr-video-$(id -u)-<qgc-pid>.shm
```

`--video-shm PATH` ပေးလျှင် `--video-source qgc` ကို အလိုအလျောက်
သတ်မှတ်သည်။ File ကို QGC က ဖန်တီးထားရမည်; မရှိသေးလျှင် app က
`waiting for QGC frames` ဖြင့် စောင့်ပြီး ရှာဖွေသည်။

UDP pipeline နှင့်:

```bash
./build/meta-vr-qgcs \
  --mavlink-listen 127.0.0.1:14445 \
  --video-pipeline 'udpsrc port=5600 caps="application/x-rtp,media=video,encoding-name=H264,payload=96" ! rtph264depay ! h264parse ! avdec_h264'
```

အဓိက option များ:

| Option | အဓိပ္ပါယ် |
|---|---|
| `--config PATH` | YAML profile သတ်မှတ် |
| `--qgc-managed` | stdout တွင် JSON status events သာ ထုတ် (QGC plugin အတွက်) |
| `--mavlink-listen HOST:PORT` | MAVLink UDP bind address (default `0.0.0.0:14551`) |
| `--no-mavlink` | MAVLink receiver ပိတ် |
| `--video-source stream\|qgc` | ဗီဒီယို source (`stream` = GStreamer, `qgc` = QGC shared memory; default `stream`) |
| `--video-shm PATH` | QGC shared-memory video file (`--video-source qgc` ကို ပါ သတ်မှတ်သည်) |
| `--video-uri URI` | RTSP URI (direct stream) |
| `--video-pipeline PREFIX` | GStreamer pipeline prefix (direct stream) |
| `--no-video` | Video receiver ပိတ် |
| `--video-fullscreen` | Video quad ကို head-locked fullscreen ပြသ (default) |
| `--no-video-fullscreen` | World-locked `xr.video_size_m` quad ပြန်သုံး |
| `--no-hud` | HUD quad layer ပိတ် |
| `--control-socket PATH` | Unix control socket path |
| `--no-control` | Control socket ပိတ် |
| `-h`, `--help` | Help ပြ |

Environment variable:

| Variable | အဓိပ္ပါယ် |
|---|---|
| `META_VR_QGCS_BIN` | QGC dialog ၏ default executable path |
| `META_VR_QGC_PROFILE` | Default profile path |
| `XR_RUNTIME_JSON` | OpenXR loader သုံးမည့် runtime manifest (WiVRn မဟုတ်လျှင် မထည့်ပါနှင့်) |
| `DISPLAY` | X11/XWayland display (GLX context အတွက် လိုအပ်) |

## $\color{red}{\text{၁၀။ Control Socket ကို ကိုယ်တိုင်စမ်းခြင်း}}$

Default socket path သည် `$XDG_RUNTIME_DIR/meta-vr-qgcs-<uid>.sock` ဖြစ်သည်။
`socat` ဖြင့် စမ်းနိုင်သည်:

```bash
socat - UNIX-CONNECT:$XDG_RUNTIME_DIR/meta-vr-qgcs-$(id -u).sock
```

ပြီးလျှင် command တစ်ကြောင်းစီ ရိုက်ထည့်ပါ:

```text
status
start
stop
recenter
quit
```

Reply များသည် newline-delimited JSON ဖြစ်သည်။ ဥပမာ `status` reply:

```json
{"state":"running","message":"","profile":"/home/mr_robot/Desktop/Git/meta_vr_qgcs/profiles/app.yaml","runtime":"WiVRn","system":"Meta Quest 3S","session":"FOCUSED","mavlink_enabled":true,"mavlink_listen":"127.0.0.1:14445","mavlink_link":true,"mavlink_age_ms":12.3,"video_state":"live 1280x720","video_width":1280,"video_height":720,"video_fps":30.0,"fps":89.9,"frame_time_ms":2.1,"controller":"...","qgc_managed":true,"pid":12345}
```

## $\color{red}{\text{၁၁။ ပြဿနာဖြေရှင်းခြင်း}}$

### $\color{cyan}{\text{VR Off / Executable not found}}$

- Dialog ၏ `Executable` field တွင် `meta-vr-qgcs` AppImage/binary ၏
  absolute path ကို ထည့်ပါ (default သည် build/install ထဲက
  `meta-vr-qgcs.AppImage` ကို ရှာမည်)။
- သို့မဟုတ် `META_VR_QGCS_BIN` environment variable သတ်မှတ်ပါ။
- Submodule AppImage ရှိကြောင်း `ls -l myanmar_developer/meta_vr_qgcs/dist/`
  နှင့် QGC build dir ထဲ copy ဖြစ်ကြောင်း `ls -l build_22/meta-vr-qgcs.AppImage`
  ကို စစ်ပါ။ Executable permission မရှိလျှင် `chmod +x` လုပ်ပါ။

### $\color{cyan}{\text{WiVRn auto-start မလုပ်ခြင်း / Not found; start WiVRn manually}}$

- Dialog ရဲ့ `Auto-start WiVRn server if not running` checkbox checked ဖြစ်ကြောင်း
  စစ်ပါ။
- Flatpak ဖြင့် တပ်ဆင်ထားလျှင် `flatpak info io.github.wivrn.wivrn` အောင်မြင်ကြောင်း
  စစ်ပါ။ Native ဖြင့် တပ်ဆင်ထားလျှင် `which wivrn-server` ရှိကြောင်း စစ်ပါ။
- WiVRn ကို ကိုယ်တိုင်ဖွင့်လိုလျှင် `flatpak run io.github.wivrn.wivrn` ကို run ပါ။
  QGC သည် WiVRn ကို auto-start လုပ်ပြီးနောက် QGC ပိတ်ချိန်တွင် WiVRn ကို မရပ်ပါ။

### $\color{cyan}{\text{waiting-runtime / xrCreateInstance failed: XrResult -51}}$

- WiVRn server မလည်ပတ်သေးခြင်း၊ Quest မချိတ်ဆက်ရသေးခြင်း သို့မဟုတ် active OpenXR
  runtime manifest မမှန်ခြင်း။
- Dialog ၏ `WiVRn` status ကို စစ်ပါ။ Auto-start enabled ဖြစ်ပြီး `Starting WiVRn
  server` ပြရင် ခဏစောင့်ပါ — companion က runtime ကို ၂ စက္ကန့်တစ်ကြိမ် ပြန်စမ်းနေသည်။
- WiVRn ကိုဖွင့်ပြီး Quest connect လုပ်ပါ။ App က ၂ စက္ကန့်တစ်ကြိမ် ပြန်လည်ကြိုးစားနေသဖြင့်
  restart မလိုအပ်ပါ။
- `cat ~/.config/openxr/1/active_runtime.json` နှင့် `echo "$XR_RUNTIME_JSON"` ကို စစ်ပါ။

### $\color{cyan}{\text{DISPLAY is not set / GLX error}}$

- `meta-vr-qgcs` သည် OpenXR Xlib/OpenGL binding အတွက် X11 သို့မဟုတ် XWayland
  display လိုအပ်သည်။ QGC ကို graphical session အတွင်း (DISPLAY ရှိသော terminal/stdout
  မှ) run ပါ။
- Headless server ပေါ်တွင် SSH session မှ run မလုပ်ပါနှင့်။

### $\color{cyan}{\text{MAVLink telemetry မရ (No telemetry)}}$

- QGC သည် ယာဉ်နှင့် ချိတ်ဆက်ထားပြီး telemetry အဝင်ရှိကြောင်း စစ်ပါ။
- Dialog တွင် `MAVLink listen` နှင့် warning ကို ကြည့်ပါ။ Forward host သည်
  `localhost:14445` သို့မဟုတ် `127.0.0.1:<port>` ကဲ့သို့ local loopback ဖြစ်သင့်သည်။
- Port ကို အခြား process မသုံးနေကြောင်း စစ်ပါ:

```bash
ss -ulpn | grep -E '14445|14551'
```

- QGC ၏ MAVLink forwarding setting ကို enable လုပ်ပြီး မရသေးလျှင် QGC ကို restart
  လုပ်ပါ။

### $\color{cyan}{\text{Video မပေါ် / waiting for QGC frames / waiting for frames / error}}$

- `Video source` သည် `QGC Video View` ဖြစ်လျှင် QGC ၏ Video View တွင် video
  အမှန်တကယ် ပေါ်နေကြောင်း (analog/digital receiver သို့မဟုတ် `/dev/video9`
  စသည်) စစ်ပါ။ QGC Video Settings တွင် video source enable ဖြစ်ရမည်။
  QGC Video View ပေါ်နေပြီး dialog တွင် `live WxH (QGC)` ပြလျှင် shared-memory
  ဖရိမ်များ ရောက်နေပြီဖြစ်ပြီး VR မပေါ်သေးတာက OpenXR/Quest connection
  (state တွင် `Waiting for OpenXR runtime/headset`) ကြောင့်ဖြစ်နိုင်သည်။
- QGC dialog တွင် `Video` status က `waiting for QGC frames` ဖြစ်နေလျှင် QGC
  Video View ဖရိမ် မထွက်သေးခြင်း သို့မဟုတ် shared-memory path မကိုက်ခြင်း
  ဖြစ်နိုင်သည်။ `ls -l /dev/shm/qgc-vr-video-*.shm` ဖြင့် file ရှိကြောင်း
  စစ်ပါ။ QGC နှင့် `meta-vr-qgcs` နှစ်ခုလုံး တူညီသော user အောက်တွင် run
  နေရမည်။
- `Direct stream (URI / pipeline)` ဖြစ်လျှင် RTSP URL သို့မဟုတ် pipeline prefix
  ကို စစ်ပါ။ Custom pipeline တွင် နောက်ဆုံး `appsink` ကို မထည့်ရပါ။
- GStreamer plugins ရှိကြောင်း စစ်ပါ:

```bash
gst-inspect-1.0 uridecodebin
gst-inspect-1.0 rtspsrc
gst-inspect-1.0 avdec_h264
```

- Network/防火墙 ကြောင့် camera stream မရခြင်း မဟုတ်ကြောင်း PC ပေါ်တွင်
  `gst-launch-1.0` ဖြင့် အရင်စမ်းပါ။
- App သည် frame ကို profile ၏ `video.width` × `video.height` သို့ scale လုပ်သည်။
  Pipeline source က frame size မထုတ်နိုင်လျှင် profile resolution ကို ပြင်ပါ။
- QGC Video Settings တွင် RTSP URL မှားနေလျှင် dialog ၏ `Video URI` field တွင်
  မှန်ကန်သော URL ကို တိုက်ရိုက်ထည့်ပါ။

### $\color{cyan}{\text{QGC Video View မှ Video မပေါ် / invalid QGC shared memory header / size mismatch}}$

- `meta-vr-qgcs` ကို QGC dialog မှတဆင့်သာ စတင်ပါ (shared-memory path ကို
  အလိုအလျောက် ပေးမည်)။ Standalone စမ်းလျှင် QGC ဖန်တီးထားသော file path ကို
  အတိအကျ ပေးပါ။
- File သည် QGC process တစ်ခုနှင့်တစ်ခု မတူသော path/version ဖြစ်နေလျှင် QGC
  နှင့် `meta-vr-qgcs` နှစ်ခုလုံးကို update/rebuild လုပ်ပါ။ Shared-memory layout
  version မကိုက်လျှင် `invalid QGC shared memory header` ပြမည်။
- QGC ကို ပိတ်လိုက်လျှင် shared-memory file ကို ရှင်းလင်းပေးသဖြင့်
  `meta-vr-qgcs` ကို QGC မရှိဘဲ run ထားလျှင် `waiting for QGC frames` ဖြစ်နိုင်သည်။

### $\color{cyan}{\text{VR session ရပ်ထားပြီး ပြန်မစခြင်း}}$

- `Stop VR` သည် session ကိုသာ ရပ်သည်။ `Start VR` ကို ထပ်နှိပ်ပါ။
- Process ပျက်သွားလျှင် `Start VR` က process အသစ်ပြန်စတင်ပေးသည်။
- Error ရှိလျှင် dialog ၏ error banner နှင့် QGC log (`VRBridge.Controller` category)
  ကို ကြည့်ပါ။

### $\color{cyan}{\text{QGC မှာ VR button မပေါ်}}$

- ဤ repository ၏ နောက်ဆုံး VR bridge code ပါသော QGC build ကို run နေကြောင်း စစ်ပါ။
- QGC rebuild လုပ်ပြီး `build/Debug/QGroundControl` (သို့မဟုတ် သင့် build output)
  ကို အသုံးပြုပါ။

## $\color{red}{\text{၁၂။ လုံခြုံရေးနှင့် လက်ရှိ ကန့်သတ်ချက်များ}}$

- လက်ရှိတွင် `meta-vr-qgcs` သည် telemetry/video ကို **read-only** အနေဖြင့်သာ
  အသုံးပြုသည်။ Controller input ကို HUD တွင်သာ ပြပြီး ယာဉ်သို့ command မပို့ပါ။
- MAVLink forwarding ကို loopback (`127.0.0.1`/`localhost`) တွင် ထားရှိရန်
  အကြံပြုသည်။ Control socket ကို permission `0600` ဖြင့် ဖန်တီးပြီး process ပိတ်ချိန်
  ဖျက်ပေးသည်။
- လက်ရှိ milestone တွင် controller → vehicle `MANUAL_CONTROL` နှင့် head pose →
  gimbal/camera မပါသေးပါ။ ၎င်းတို့ကို နောက်မှတ်တိုင်းတွင် safety gating (deadman
  switch၊ link loss neutral၊ arming/mode gating) ဖြင့် ထည့်မည်ဖြစ်သည်။
- Stereo/left-right video layer များနှင့် HUD အပြင် dashboard UI မပါသေးပါ။
- QGC Video View mirror တွင် raw video frame အပြင် BYN Catch ၏ detection boxes
  (အစိမ်း)၊ tracked box (အနီ) နှင့် tracker state ကို optional shared-memory
  overlay extension မှတဆင့် VR video quad ပေါ်သို့ ထပ်ရေးဆွဲပြသသည်။
- VR မှ trigger လုပ်ခြင်းသည် detection box ရွေးချယ်ပြီး tracker/catch handoff
  စတင်စေခြင်းဖြစ်သည်; VR မှ ယာဉ်သို့ တိုက်ရိုက် `MANUAL_CONTROL` မပို့ပါ။
