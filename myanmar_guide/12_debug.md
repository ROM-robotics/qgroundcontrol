# $\color{#00c853}{\text{Debug လမ်းညွှန်}}$

## $\color{red}{\text{Q1 — ROM DEBUG နဲ့ color debug log များကို ဘယ်လိုစီစဉ်ထားသလဲ။ Detector မှ PNG output အထိ ဘယ်လိုကြည့်မလဲ။ Release မှာ ဘယ်လိုဖယ်ရမလဲ။}}$
Code: `ROM_DEBUG`

**Q:** detector, LightTracker, follower (PNG), follower (RL/BC), BYN Catch mode တို့က debug
log တွေကို color ခွဲပြီး `rom::cout` / `rom::Color` နဲ့ ထုတ်ချင်တယ်။ PNG-only guidance
အထိ ဘယ် log တွေ ဘယ်လိုထွက်မလဲ၊ ဘယ်လို format/color ထားမလဲ။ `ROM_DEBUG` ကို
ဘယ်လိုသတ်မှတ်မလဲ၊ Release ထုတ်တဲ့အခါ ဘယ်လိုဖယ်မလဲ။

**A:**

### $\color{cyan}{\text{1. Debug flag}}$

`src/Toolbar/CMakeLists.txt` တွင် CMake option နှစ်ခု ထည့်ထားသည်-

```cmake
option(QGC_ROM_DEBUG "Enable ROM_DEBUG colored logs for BYN Catch/detector/LightTracker" ON)
option(QGC_BYN_CSV_LOG "Enable BYN Catch PNG CSV logging" ON)

if(QGC_ROM_DEBUG)
    target_compile_definitions(ToolbarModule PRIVATE ROM_DEBUG)
    target_compile_definitions(byn_drone_detector PRIVATE ROM_DEBUG)
    target_compile_definitions(byn_drone_follower PRIVATE ROM_DEBUG)
endif()

if(QGC_BYN_CSV_LOG)
    target_compile_definitions(ToolbarModule PRIVATE QGC_BYN_CSV_LOG)
endif()
```

- Debug လုပ်နေစဉ်: `QGC_ROM_DEBUG=ON` (default) → `ROM_DEBUG` compile definition ရမည်။
- Release မထုတ်မီ: configure လုပ်တဲ့အခါ `-DQGC_ROM_DEBUG=OFF` ပေးပါ။
  သို့မဟုတ် `src/Toolbar/CMakeLists.txt` ထဲက `option(...)` နဲ့ `if(QGC_ROM_DEBUG) ... endif()`
  block ကို ဖယ်ပါ (သို့မဟုတ် default `OFF` ပြောင်းပါ)။
- `QGC_BYN_CSV_LOG=ON` (default) → `QGC_BYN_CSV_LOG` compile definition ရပြီး BYN PNG CSV
  logging run မည်။ ၎င်းသည် `QGC_ROM_DEBUG` နှင့် မသက်ဆိုင်ပါ။ CSV မလိုလျှင်
  `-DQGC_BYN_CSV_LOG=OFF` ပေးပါ။
- `ROM_DEBUG` မသတ်မှတ်ထားရင် အောက်ပါ macro အားလုံးက `do {} while (0)` ဖြစ်သွားပြီး
  debug string/number တွေ ဘယ်လိုမှ မထွက်ပါ။ CSV ကို `QGC_BYN_CSV_LOG=ON` ဖြင့်
  သီးခြားဆက်ရေးနိုင်ပါသည်။

### $\color{cyan}{\text{2. Shared headers / macros}}$

Debug log အားလုံးကို header နှစ်ခုမှာ စုထားသည်-

- `myanmar_developer/byn_drone_detector/include/byn_drone_detector/debug_log.hpp`
  → Detector, LightTracker, BYN Catch, Video
- `myanmar_developer/byn_drone_follower/include/byn/debug_log.hpp`
  → Follower (PNG), Follower (RL/BC)

`rom::tools::cout` ကို `rom::tools::Color` နဲ့ သုံးပြီး statement တစ်ခုလျှင်
timestamp + color + reset + newline ကို တစ်ကြောင်းတည်း ထုတ်ပေးသည်။ `\n` ကို
ကိုယ်တိုင် မထည့်ရပါ။

Detector-side macro များ (`byn_drone_detector/debug_log.hpp`):

```cpp
#ifdef ROM_DEBUG
#define BYN_ROM_DEBUG(color, ...) \
    do { ::rom::tools::cout << (color) << __VA_ARGS__; } while (0)

#define BYN_DEBUG_DETECTOR(...) \
    BYN_ROM_DEBUG(::byn_debug::kDetector, "[BYN][DETECTOR] " << __VA_ARGS__)
#define BYN_DEBUG_LIGHT_TRACKER(...) \
    BYN_ROM_DEBUG(::byn_debug::kLightTracker, "[BYN][LIGHT_TRACKER] " << __VA_ARGS__)
#define BYN_DEBUG_CATCH(...) \
    BYN_ROM_DEBUG(::byn_debug::kCatch, "[BYN][CATCH] " << __VA_ARGS__)
#define BYN_DEBUG_VIDEO(...) \
    BYN_ROM_DEBUG(::byn_debug::kVideo, "[BYN][VIDEO] " << __VA_ARGS__)
#else
#define BYN_ROM_DEBUG(color, ...) do {} while (0)
#define BYN_DEBUG_DETECTOR(...) do {} while (0)
#define BYN_DEBUG_LIGHT_TRACKER(...) do {} while (0)
#define BYN_DEBUG_CATCH(...) do {} while (0)
#define BYN_DEBUG_VIDEO(...) do {} while (0)
#endif
```

Follower-side macro များ (`byn/debug_log.hpp`):

```cpp
#ifdef ROM_DEBUG
#define BYN_FOLLOWER_DEBUG(color, ...) \
    do { ::rom::tools::cout << (color) << __VA_ARGS__; } while (0)

#define BYN_DEBUG_FOLLOWER_PNG(...) \
    BYN_FOLLOWER_DEBUG(::byn_debug::kFollowerPng, "[BYN][FOLLOWER][PNG] " << __VA_ARGS__)
#define BYN_DEBUG_FOLLOWER_RL(...) \
    BYN_FOLLOWER_DEBUG(::byn_debug::kFollowerRl, "[BYN][FOLLOWER][RL] " << __VA_ARGS__)
#else
#define BYN_FOLLOWER_DEBUG(color, ...) do {} while (0)
#define BYN_DEBUG_FOLLOWER_PNG(...) do {} while (0)
#define BYN_DEBUG_FOLLOWER_RL(...) do {} while (0)
#endif
```

### $\color{cyan}{\text{3. Color allocation}}$

| အပိုင်း | Macro | Color | Log prefix | ထွက်သော log အမျိုးအစား |
|---|---|---|---|---|
| Detector / YOLO | `BYN_DEBUG_DETECTOR` | `Color::Green` (အစိမ်း) | `[BYN][DETECTOR]` | model path/load, CUDA/CPU, detect input output shape, raw detections + boxes, publish count |
| LightTracker | `BYN_DEBUG_LIGHT_TRACKER` | `Color::Yellow` (အဝါ) | `[BYN][LIGHT_TRACKER]` | model dir/load, `startTracking`, init target pos/size, track pos/size/score/lost, tracking state |
| Follower (PNG) | `BYN_DEBUG_FOLLOWER_PNG` | `Color::BrightBlue` (အပြာ) | `[BYN][FOLLOWER][PNG]` | init config, begin_tracking, detection bbox/fresh, png_init, LOS/PNG angle update, yaw/vz PID, hybrid blend, **final PNG output**, publish/coast/hover/done |
| Follower (RL/BC) | `BYN_DEBUG_FOLLOWER_RL` | `Color::BrightMagenta` (ပန်းခရမ်း) | `[BYN][FOLLOWER][RL]` | RL policy enabled/disabled status, `bc_v2 mode=SHADOW/ACTIVE` command |
| BYN Catch mode / state | `BYN_DEBUG_CATCH` | `Color::Cyan` (cyan) | `[BYN][CATCH]` | singleton, start/cancel, state/status transfer, handoff, Offboard request/confirmed, stop/failsafe, vehicle mode change, MAV command result, `beginTracking`, actual measured `freq` (stream/guidance/control Hz, interval min/avg/max) |
| Video sink / frame | `BYN_DEBUG_VIDEO` | `Color::Magenta` (magenta) | `[BYN][VIDEO]` | `setVideoSink` bind/clear (sink pointer/owner/running), detector worker start, video frame transport |

Log အားလုံးကို `key=value` format တူညီစွာ ရေးထားသည်။ Log မများလွန်းအောင်-

- Detector/LightTracker: အစပိုင်း frame အနည်းငယ်နဲ့ နောက်ပိုင်း frame ၂၅ တစ်ခါ
- Follower PNG/RL: အစပိုင်း ticks အနည်းငယ်နဲ့ နောက်ပိုင်း ၅၀/၁၀၀ တစ်ခါ
- BYN Catch `freq`: stream timer run နေစဉ် ၁ စက္ကန့်တစ်ခါ (actual measured stream/guidance/control Hz နှင့် interval min/avg/max)
- Video frame transport: ပထမ frame နဲ့ နောက်ပိုင်း frame ၁၀၀ တစ်ခါ

သာ ထုတ်သည်။

### $\color{cyan}{\text{4. သုံးပုံ}}$

```cpp
#include "byn_drone_detector/debug_log.hpp"   // detector / catch / video
// or
#include "byn/debug_log.hpp"                  // follower PNG / RL

BYN_DEBUG_DETECTOR("model loaded path=" << modelPath.toStdString());
BYN_DEBUG_DETECTOR("detect result frame=" << sequence << " boxes=" << results.size());

BYN_DEBUG_LIGHT_TRACKER("track pos=(" << pos.x << "," << pos.y
    << ") score=" << score << " lost=" << lost);

BYN_DEBUG_FOLLOWER_RL("policy=disabled USE_GG_28_BC_STEP_7_MLP_V4_PPO=0 png_only=1");
BYN_DEBUG_FOLLOWER_PNG("output vx=" << final_vx_cmd
    << " vy=" << final_vy_cmd << " vz=" << final_vz_cmd
    << " yaw_rate=" << applied_yaw_rate);

BYN_DEBUG_CATCH("state=" << stateName().toStdString());
BYN_DEBUG_VIDEO("bind sink=" << (const void*)videoSink
    << " owner=" << (const void*)owner << " running=" << _running);
```

### $\color{cyan}{\text{5. Detector မှ PNG Output အထိ log flow}}$

BYN Catch တွင် drift ဖြစ်တဲ့အချိန်/Target ရွေးချယ်ချိန်မှာ အောက်ပါအတိုင်း အဆင့်လိုက်
ထွက်မည်။ RL/BC policy ကို လက်ရှိ `USE_GG_28_BC_STEP_7_MLP_V4_PPO=0` ထားသဖြင့်
guidance သည် **PNG-only** ဖြစ်ပြီး drone ကို PNG output က မောင်းသည်။

```text
[BYN][VIDEO] bind sink=... owner=... running=true
[BYN][DETECTOR] model path=.../mujoco_drone.onnx
[BYN][DETECTOR] ONNX model loaded path=... input=images [1, 3, 640, 640] output=output0
[BYN][DETECTOR] detect frame=1 bgr=720x576
[BYN][DETECTOR] detect input=720x576 output=25200x6 detections=6
[BYN][DETECTOR]   box[0] x=... y=... w=... h=... conf=... class=0
[BYN][DETECTOR] detect result frame=1 boxes=6
[BYN][DETECTOR] publish seq=1 count=6

            (operator clicks green box)

[BYN][CATCH] beginTracking seq=... box=(...)
[BYN][LIGHT_TRACKER] request track seq=...
[BYN][LIGHT_TRACKER] startTracking seq=... normalized=(...)
[BYN][LIGHT_TRACKER] tracking=true
[BYN][LIGHT_TRACKER] init ok seq=... pixel=(...) image=720x576
[BYN][LIGHT_TRACKER] track frame=... pos=(...) size=(...) box=(...) score=... lost=false

[BYN][CATCH] tracking began in search state -> handoff
[BYN][CATCH] begin handoff from state=POSITION_SEARCH
[BYN][CATCH] state=CATCH_HANDOFF
[BYN][CATCH] handoff timers started coastTimeout=... detectionTimeout=...
[BYN][CATCH] requesting Offboard
[BYN][CATCH] Offboard confirmed
[BYN][CATCH] state=CATCH_TRACKING

[BYN][FOLLOWER][RL] policy=disabled USE_GG_28_BC_STEP_7_MLP_V4_PPO=0 png_only=1
[BYN][FOLLOWER][PNG] init image=... focal=... N_png=... approach=0 yaw_control=0 fov_guard=1 terminal_climb_through=1 terminal_climb_width_ratio=0.15 terminal_centered_width_ratio=0.08 terminal_centered_error_ratio=0.5 terminal_center_full_ratio=0.4 terminal_center_stop_ratio=0.75 terminal_saturation_ratio=0.9 terminal_min_climb=1.0 stop_width_ratio=1.0
[BYN][FOLLOWER][PNG] begin_tracking state=INTERCEPT image=720x576 focal=240 png_only=1
[BYN][FOLLOWER][PNG] detection bbox=(...) fresh=1 yaw_fresh=... lost_frames=0 state=...
[BYN][FOLLOWER][PNG] png_init LOS_v=... LOS_z=... velocity_norm=...
[BYN][FOLLOWER][PNG] guidance ex=... ey=... LOS=(...) dLOS=(...) angle=(...)
[BYN][FOLLOWER][PNG] yaw_pid dt=... raw=... yaw_rate=...
[BYN][FOLLOWER][PNG] vz raw=... pid=... final=...
[BYN][FOLLOWER][PNG] vz_pid i_term=...
[BYN][FOLLOWER][PNG] hybrid blend=... png=(...) approach=(...) final=(...)
[BYN][FOLLOWER][PNG] output vx=... vy=... vz=... yaw_rate=0 png=(...) blend=... ex=... ey=... bbox=(...) vz_latch=0 climb_through=... fov_guard=...
[BYN][FOLLOWER][PNG] publish vx=... vy=... vz=... yaw_rate=... state=...
[BYN][CATCH] freq stream_hz=... sends=... window_ms=... avg_ms=... min_ms=... max_ms=... guidance_hz=... control_hz=... state=CATCH_TRACKING vx=... vy=... vz=... yaw_rate=...

            (vision lost)

[BYN][FOLLOWER][PNG] state=COAST lost_frames=... v=(...)
[BYN][FOLLOWER][PNG] state=HOVER_LOST publish vx=0 vy=0 vz=0 yaw_rate=0 detect_w=...
[BYN][CATCH] state=HOVER_LOST
[BYN][CATCH] status running=false
[BYN][CATCH] freq stream_hz=... sends=... window_ms=... avg_ms=... min_ms=... max_ms=... guidance_hz=0 control_hz=... state=HOVER_LOST vx=0 vy=0 vz=0 yaw_rate=0

            (simulator ground-truth capture)

[capture] ground-truth runner_drone captured at t=...
[BYN][CATCH] ground truth caught body="runner_drone" sim_time_s=... state=CATCH_TRACKING
[BYN][CATCH] status caught=true
[BYN][CATCH] state=CAUGHT
[BYN][FOLLOWER][PNG] csv saved path=".../byn_png_...csv" rows=... error=0 reason=caught
```

Ground-truth capture file default path သည် `/tmp/byn_catch_capture.json`
ဖြစ်ပြီး simulator နှင့် QGC နှစ်ဖက်လုံးတွင် `BYN_CATCH_CAPTURE_FILE`
သို့မဟုတ် simulator CLI `--capture-file` ဖြင့် ပြောင်းနိုင်သည်။ CSV ကို
`HOVER_LOST` အတွင်းထိ ဖွင့်ထားသဖြင့် capture သည် `HOVER_LOST` ပြီးမှ
ဖြစ်လျှင်လည်း နောက်ဆုံး row တွင် `caught=1`, `caught_time_s=...` ပါမည်;
`csv saved ... reason=caught` log သည် capture ရပြီးမှ ထွက်သည်။

RL/BC policy ကို နောင်တွင် enable လုပ်ပါက `BYN_DEBUG_FOLLOWER_RL` အောက်တွင်
`bc_v2 mode=SHADOW/ACTIVE ready=1 cmd=(...)` များ ထပ်တိုးထွက်မည်။

### $\color{cyan}{\text{6. Debug လုပ်ရာတွင် စစ်ရမည့်အချက်များ}}$

- `[BYN][CATCH] singleton created` သည် **တစ်ကြောင်းတည်း** ဖြစ်ရမည်။
- BYN Catch စတင်ချိန်တွင် `[BYN][DETECTOR] setActive=true sink=true` ဖြစ်ရမည်။
- Detector log တွင် `detections=6` နှင့် `publish seq=... count=6` များ ပေါ်ရမည်။
- Green box ကို click လုပ်ပြီးမှသာ `[BYN][CATCH] beginTracking` နှင့်
  `[BYN][LIGHT_TRACKER] startTracking/init ok/track frame=...` များ ပေါ်ရမည်။
- Click ပြီး LightTracker log မပေါ်ပါက overlay click မရောက်ခြင်း (ဥပမာ
  `FlyViewVideo.qml` ရဲ့ `flyViewVideoMouseArea` က click ကို ဖမ်းစားနေခြင်း) ကို စစ်ပါ။
- Offboard confirm ပြီးနောက် `[BYN][FOLLOWER][PNG] output ...` နှင့်
  `[BYN][CATCH] stream ...` များမှာ PNG-only velocity/yaw setpoint ကို ပြသင့်သည်။

### $\color{cyan}{\text{7. ဘယ် file က ဘယ် log ထုတ်သလဲ}}$

| File | Log အမျိုးအစား |
|---|---|
| `myanmar_developer/byn_drone_detector/src/yolo_detector.cpp` | Detector model load, detect output/detections/boxes |
| `myanmar_developer/byn_drone_detector/src/LightTrack.cpp` | LightTracker model load, init pos/size, track score |
| `myanmar_developer/byn_catch/BynDroneDetector.cc` | Detector worker/frames/publish, LightTracker request/init/track/lost |
| `myanmar_developer/byn_drone_follower/src/vision_png_follower.cpp` | Follower (PNG) & Follower (RL/BC) logs |
| `myanmar_developer/byn_catch/BynCatchController.cc` | BYN Catch start/state/handoff/Offboard/stop/failsafe/final stream setpoint |
| `myanmar_developer/byn_catch/BynCatchStatus.cc` | singleton, running, video sink bind/clear, tracking request/state |

### $\color{cyan}{\text{8. Release checklist}}$

1. `QGC_ROM_DEBUG` ကို `OFF` ပေးပြီး configure/build လုပ်ပါ (သို့မဟုတ် CMake ထဲက debug block ဖယ်ပါ)။
   CSV လည်း မလိုလျှင် `QGC_BYN_CSV_LOG=OFF` ပါ ပေးပါ။
2. Release log ထဲမှာ `[BYN][DETECTOR]`, `[BYN][LIGHT_TRACKER]`, `[BYN][FOLLOWER][PNG]`,
   `[BYN][FOLLOWER][RL]`, `[BYN][CATCH]`, `[BYN][VIDEO]` မပါကြောင်း စစ်ပါ။
3. Release မှာ `ROM_DEBUG` မသတ်မှတ်ထားရင် debug log များ လုံးဝမထွက်ပါ။
   `QGC_BYN_CSV_LOG=ON` ထားလျှင် CSV သည် debug log မပါဘဲ ဆက်ရေးမည်။

---

## $\color{red}{\text{Ubuntu 22 Docker Build Command}}$

Terminal ကို repo root မှာဖွင့်ပြီး run ပါ။ **QGC ကို run နေဆဲဆိုရင် `cmake --install`
မလုပ်မီ အရင် close လုပ်ထားပါ** (မဟုတ်ရင် AppImage ကို overwrite လုပ်တဲ့အခါ
`Text file busy` ဖြစ်နိုင်ပါတယ်)။

```bash
mkdir -p "$PWD/.cache/CPM" "$PWD/build_22"

docker run --rm \
  --cap-add SYS_ADMIN \
  --device /dev/fuse \
  --security-opt apparmor:unconfined \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -e APPIMAGE_EXTRACT_AND_RUN=1 \
  -v "$PWD:/project/source" \
  -v "$PWD/build_22:/project/build_22" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc 'qt-cmake -S /project/source -B /project/build_22 -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DQGC_STABLE_BUILD=ON \
    -DQGC_ROM_DEBUG=ON \
    -DQGC_ENABLE_VR=ON \
    -DCPM_SOURCE_CACHE=/project/cpm-cache \
    -DPython3_EXECUTABLE=/opt/qgc-venv/bin/python &&
  cmake --build /project/build_22 --target all --parallel &&
  cmake --install /project/build_22 --config Release &&
  cmake --build /project/build_22 --target qgc-package'
```

- Debug log ပါချင်ရင်: `-DQGC_ROM_DEBUG=ON`
- Release အတွက် debug log ဖယ်ချင်ရင်: `-DQGC_ROM_DEBUG=OFF`
- BYN PNG CSV ရေးချင်ရင်: `-DQGC_BYN_CSV_LOG=ON` (default)
- CSV လုံးဝမရေးချင်ရင်: `-DQGC_BYN_CSV_LOG=OFF`
- VR bridge, VR toolbar UI နှင့် bundled `meta-vr-qgcs` AppImage ပါချင်ရင်: `-DQGC_ENABLE_VR=ON` (default)
- VR မပါဘဲ QGC build လုပ်ချင်ရင်: `-DQGC_ENABLE_VR=OFF` (VR video bridge နှင့် companion bundle မပါဝင်ပါ)
- `QGC_ENABLE_VR` ကို ပြောင်းပြီး build လုပ်ရင် configure အဆင့်ကို `qt-cmake` နဲ့ အရင် run ပါ။
  `build_22` မှာ VR ON build ဟောင်းရှိပြီး OFF ကို ပြောင်းလျှင် `build_22/AppDir` ထဲက
  `meta-vr-qgcs.AppImage` ဟောင်း မကျန်အောင် `build_22/AppDir` ကို ရှင်းပြီး package လုပ်ပါ။
- `build_22` ကို configure လုပ်ပြီးသားဖြစ်ပြီး incremental rebuild ပဲလုပ်ချင်ရင်
  `qt-cmake` အပိုင်းကို ချန်ပြီး အောက်ပါအတိုင်း run နိုင်သည်-

```bash
docker run --rm \
  --entrypoint /bin/bash \
  -e CPM_SOURCE_CACHE=/project/cpm-cache \
  -e APPIMAGE_EXTRACT_AND_RUN=1 \
  -v "$PWD:/project/source" \
  -v "$PWD/build_22:/project/build_22" \
  -v "$PWD/.cache/CPM:/project/cpm-cache" \
  romrobotics/qgroundcontrol_builder:ubuntu22-v5.1.5 \
  -lc 'cmake --build /project/build_22 --target all --parallel &&
  cmake --install /project/build_22 --config Release &&
  cmake --build /project/build_22 --target qgc-package'
```

- `APPIMAGE_EXTRACT_AND_RUN=1` ကို container ထဲမှာ FUSE mount မရတဲ့အခါ
  AppImage tools အလုပ်လုပ်နိုင်ဖို့ ထည့်ထားပါတယ်။
- Output များ: `build_22/QGroundControl-x86_64.AppImage`,
  `build_22/QGroundControl_<version>_amd64.deb`
