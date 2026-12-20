# $\color{#00c853}{\text{PNG in Catchy Project — Current Implementation}}$

## $\color{red}{\text{1. အကျဉ်းချုပ်နှင့် လက်ရှိ Scope}}$

ဤစာတမ်းသည် **Catchy project ရဲ့ လက်ရှိ code** အတိုင်း PNG guidance နှင့်
BYN Catch integration ကို အစီအစဉ်ကျနစွာ ဖော်ပြထားသည်။

- QGC side: `BynCatchController`, `BynCatchStatus`, `BynDroneDetector`,
  `BynVehicleAdapter`, `VisionPngFollower`
- Vision: YOLO green detection (`mujoco_drone.onnx`) နှင့် LightTracker
  (`lighttrack_init.onnx`, `lighttrack_update.onnx`)
- Flight control: PX4 Offboard velocity + yaw-rate setpoint stream
  (`SET_POSITION_TARGET_LOCAL_NED`, 25 Hz)
- Guidance: **PNG-only**; RL/BC policy disabled
- Upward camera: yaw locked to `0`, FOV guard active, terminal close-target climb-through active, demo vertical latch disabled
- Catch completion: simulator ground-truth capture file → `caught = true` → `CAUGHT` → auto `Position` mode request → `IDLE` manual control

Firmware support သည် `FirmwarePlugin` virtuals ပေါ် မူတည်သည်။
`supportsGuidedVelocityControl()` မရှိသော firmware (ဥပမာ APM) တွင်
BYN Catch ကို enable မလုပ်ပါ။

---

## $\color{red}{\text{2. File Map နှင့် Component တာဝန်များ}}$

| File / Component | တာဝန် |
|---|---|
| `myanmar_developer/byn_catch/BynCatchController.{h,cc}` | State machine၊ orbit/position search၊ handoff၊ tracking/coast/hover/caught/stop၊ capture file poll၊ CSV logging |
| `myanmar_developer/byn_catch/BynCatchStatus.{h,cc}` | QML singleton vision hub; `running`, `detections`, `frameSequence`, `frameWidth`, `frameHeight`, `tracking`, `trackedBox`, `trackingLost`, `caught` |
| `myanmar_developer/byn_catch/BynDroneDetector.{h,cc}` | Worker thread YOLO detector / LightTracker; bounded recent-frame cache; adaptive gating; observation signals |
| `myanmar_developer/byn_catch/BynVehicleAdapter.{h,cc}` | `byn::Follower` adapter; Vehicle facts မှ state ဖတ်ခြင်း၊ latest velocity setpoint သိမ်းခြင်း၊ firmware plugin မှတစ်ဆင့် setpoint ပို့ခြင်း |
| `myanmar_developer/byn_drone_follower/src/vision_png_follower.cpp` | PNG guidance algorithm; LOS/PNG angle၊ vertical PID၊ FOV guard၊ yaw lock၊ coast/track-lost/done |
| `myanmar_developer/byn_drone_follower/include/byn/vision_png_follower.hpp` | `VisionPngConfig` နှင့် follower state |
| `myanmar_developer/byn_drone_follower/include/byn/follower.hpp` | Follower contract; `FollowerState`, `GuidanceTelemetry`, `VelocityYawRateSetpoint` |
| `myanmar_developer/byn_drone_follower/src/runtime.cpp` | YAML config loader; `VisionPngConfig` validation |
| `myanmar_developer/byn_drone_follower/config/vision_png_params.yaml` | Follower PNG parameter values (runtime/standalone) |
| `myanmar_developer/byn_drone_follower/config/camera_params.yaml` | Camera intrinsics/mounting description |
| `src/Toolbar/BynDroneDetectionsOverlay.qml` | Green detections၊ click hit-test၊ red tracked box၊ `caught` မြင်ကွင်း |
| `src/Toolbar/BynCatchConfirmDialog.qml` | BYN Catch confirm dialog; defaults နှင့် warning |
| `src/Toolbar/FlightModeIndicator.qml` / `FlightModeMenuIndicator.qml` | Toolbar status label (`BYN Catch ...`, `BYN Catch CAUGHT`) နှင့် dialog trigger |
| `src/Toolbar/VRVideoSinkBinding.qml` | Active video sink ကို `BynCatchStatus` သို့ bind ခြင်း |
| `src/FirmwarePlugin/FirmwarePlugin.{h,cc}` / `PX4/PX4FirmwarePlugin.{h,cc}` | Guided velocity-control virtuals; PX4 Offboard/Hold mode; velocity setpoint encoding |
| `src/Vehicle/Vehicle.{h,cc}` / `VehicleSupports.{h,cc}` | Q_INVOKABLE wrappers နှင့် capability property |
| `/home/mr_robot/Desktop/Git/catchy_aerial_interception/src/mujoco_4-1-2_px4_1-17_sim/rom_px4_mujoco_adapter/sitl_transport.py` | MuJoCo ↔ PX4 bridge; ground-truth capture file; `[capture]` နှင့် `[capture-debug]` log |
| `/home/mr_robot/Desktop/Git/catchy_aerial_interception/src/mujoco_4-1-2_px4_1-17_sim/rom_px4_mujoco_adapter/runner_drone.py` | Scripted runner; `capture_relative_position()`; capture zone check |
| `/home/mr_robot/Desktop/Git/catchy_aerial_interception/src/mujoco_4-1-2_px4_1-17_sim/models/catchy_with_x500_runner.xml` | Simulator scene; centered upward camera `pos="0 0 0.435"`, `quat="0 1 0 0"` |

---

## $\color{red}{\text{3. End to End Data Pipeline}}$

```mermaid
flowchart LR
    classDef source fill:#0277BD,stroke:#01579B,color:#FFFFFF,stroke-width:2px;
    classDef ui fill:#1565C0,stroke:#0D47A1,color:#FFFFFF,stroke-width:2px;
    classDef worker fill:#00897B,stroke:#00695C,color:#FFFFFF,stroke-width:2px;
    classDef hub fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef ctrl fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef guide fill:#F9A825,stroke:#F57F17,color:#000000,stroke-width:2px;
    classDef fw fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;
    classDef sim fill:#37474F,stroke:#263238,color:#FFFFFF,stroke-width:2px;

    SRC["Video source<br/>UVC / v4l2loopback / QtMultimedia"]:::source
    VO["VideoOutput + contentRect"]:::source
    OV["BynDroneDetectionsOverlay.qml<br/>green boxes / click / red box"]:::ui
    ST["BynCatchStatus<br/>QML singleton vision hub"]:::hub
    DET["BynDroneDetectorWorker<br/>single QThread"]:::worker
    YOLO["YOLO detect<br/>conf 0.8 / iou 0.45 / 640 square"]:::worker
    CACHE["Recent frame cache<br/>12 frames"]:::worker
    LT["LightTracker<br/>init + update ONNX"]:::worker
    GATE["Adaptive gating<br/>geometric validity"]:::worker
    CTRL["BynCatchController<br/>state machine + timers<br/>observation mailbox<br/>capture poll + CSV"]:::ctrl
    GUIDE["VisionPngFollower<br/>PNG-only guidance"]:::guide
    AD["BynVehicleAdapter<br/>FollowerState + latest setpoint"]:::guide
    FW["FirmwarePlugin / PX4FirmwarePlugin<br/>Offboard + SET_POSITION_TARGET_LOCAL_NED"]:::fw
    V["PX4 vehicle"]:::fw
    SIM["SITLTransport + RunnerDrone<br/>capture zone check"]:::sim
    CF["Capture file<br/>/tmp/byn_catch_capture.json"]:::sim

    SRC --> VO --> OV --> ST
    OV -->|click exact sequence + box| ST
    ST -->|setVideoSink| DET
    DET --> YOLO
    DET --> CACHE
    CACHE -->|clicked frame snapshot| LT
    YOLO -->|green detections| ST
    LT --> GATE
    GATE -->|valid box / lost| ST
    ST -->|trackingObservation| CTRL
    CTRL -->|DetectionObservation mailbox + control/guidance ticks| GUIDE
    GUIDE -->|VelocityYawRateSetpoint| AD
    CTRL -->|state / handoff / stop| AD
    AD -->|read facts / send setpoint| FW --> V
    SIM -->|ground truth capture JSON| CF
    CF -->|100 ms poll| CTRL
```

### $\color{cyan}{\text{3.1 Detection နှင့် Tracker Phase}}$

1. `BynCatchStatus::setRunning(true)` ခေါ်သည့်အခါ detector ကို active
   လုပ်ပြီး active video sink မှ frame များကို စတင်လက်ခံသည်။
2. Detector worker သည် frame တစ်ခုစီကို `_recentFrames` (12 frames) ထဲ
   သိမ်းသည်။
3. Search phase တွင် YOLO detection လုပ်ပြီး normalized green boxes ကို
   `BynCatchStatus.detections` သို့ ပို့သည်။
4. Operator က green box ကို click လုပ်သည့်အခါ `beginTracking(sequence, x, y, width, height)`
   ကို ခေါ်ပြီး worker ထဲက exact clicked frame snapshot နှင့် box ကို
   `LightTracker::init()` သို့ ပေးသည်။
5. Tracking phase တွင် YOLO ကို မသုံးတော့ဘဲ LightTracker ကို frame တိုင်း
   `track()` လုပ်ပြီး adaptive gating ဖြင့် စစ်သည်။
6. Valid box ကို `trackingObservation(sequence, box, lost, stampNs)` အဖြစ်
   `BynCatchStatus` သို့ ပို့သည်။
7. `BynCatchController::_onStatusTrackingObservation()` က box ကို
   `byn::DetectionObservation` (pixel box + steady-clock timestamp) အဖြစ်
   ပြောင်းပြီး latest-observation mailbox ထဲ ထည့်သည်။

### $\color{cyan}{\text{3.2 Guidance နှင့် Actuation Phase}}$

- Controller က control tick (5 ms) နှင့် guidance tick (25 ms) မှာ mailbox
  observation ကို ယူပြီး `VisionPngFollower::on_detection()`, `control_tick()`,
  `guidance_tick()` များကို ခေါ်သည်။
- Follower က `FollowerState` (roll/pitch/yaw, body-to-NED, NED velocity,
  validity) ကို `BynVehicleAdapter::state()` မှ ဖတ်သည်။
- Follower က `VelocityYawRateSetpoint` ကို `BynVehicleAdapter::apply()` သို့
  ပေးပြီး adapter က `_lastVelocitySetpoint` ကို mutex ဖြင့် သိမ်းသည်။
- Controller stream tick (40 ms, 25 Hz) က latest setpoint ကို seed velocity
  နှင့် 0.4 s linear blend လုပ်ပြီး `sendGuidedVelocityYawRate()` မှတစ်ဆင့်
  QGC `Vehicle` / firmware plugin သို့ ပို့သည်။
- `BynVehicleAdapter::publish_telemetry()` နှင့် `record()` သည် no-op /
  empty result ဖြစ်သည်; `completed` ကို false ပြန်သဖြင့် follower ရဲ့
  `DONE` auto-completion ကို မသုံးပါ။

---

## $\color{red}{\text{4. Threading နှင့် Timing}}$

| Component / Timer | Current value | တာဝန် |
|---|---:|---|
| Detector worker thread | single `QThread`; `_inFlight` guard | Video frame တစ်ခုပြီးတစ်ခု process; busy ဖြစ်နေစဉ် frame drop |
| Recent frame cache | `12` frames | Exact clicked frame snapshot ကို tracker init အတွက် သိမ်း |
| Control timer | `5 ms` (nominal 200 Hz) | Mailbox consume, `VisionPngFollower::control_tick()`, state transitions |
| Guidance timer | `25 ms` (nominal 40 Hz) | `VisionPngFollower::guidance_tick()` (LOS/PNG update) |
| Stream timer | `40 ms` (nominal 25 Hz) | `SET_POSITION_TARGET_LOCAL_NED` velocity/yaw-rate stream |
| Capture poll timer | `100 ms` | Capture JSON file ကို poll |
| Failsafe timer | `failsafeTimeoutMin` မိနစ် (default 10) | Timeout ဖြစ်လျှင် RTL path |
| Handoff warmup | `200 ms` | Seed velocity stream ပို့ပြီးမှ Offboard request |
| Offboard timeout | `2000 ms` | Offboard confirm မရလျှင် Hold path |
| Handoff blend | `0.4 s` | Seed velocity → PNG output linear blend |
| Coast timeout | `0.10 s` | Vision loss ဖြစ်ပြီး last velocity ကို ထိန်းချိန် |
| Detection timeout | `0.20 s` | Valid observation မလာလျှင် vision loss |
| Stop retry interval | `500 ms` | Hold/RTL request ထပ်မံပို့ချိန် |
| Stop fallback grace | `300 ms` | Mode confirm မရသော်လည်း Offboard မှထွက်ပြီးဟုယူချိန် |

---

## $\color{red}{\text{5. BYN Catch State Machine နှင့် Flight Mode}}$

```mermaid
flowchart LR
    classDef idle fill:#78909C,stroke:#546E7A,color:#FFFFFF,stroke-width:2px;
    classDef search fill:#00838F,stroke:#005662,color:#FFFFFF,stroke-width:2px;
    classDef handoff fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef track fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef loss fill:#EF6C00,stroke:#E65100,color:#FFFFFF,stroke-width:2px;
    classDef caught fill:#00695C,stroke:#003D33,color:#FFFFFF,stroke-width:2px;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;

    IDLE["IDLE"]:::idle -->|Confirm + Orbit| ORBIT["ORBIT_SEARCH<br/>PX4 Orbit"]:::search
    IDLE -->|Confirm + Position search| POSITION["POSITION_SEARCH<br/>operator current mode"]:::search
    ORBIT -->|click target| HANDOFF["CATCH_HANDOFF"]:::handoff
    POSITION -->|click target| HANDOFF
    HANDOFF -->|Offboard confirmed| TRACK["CATCH_TRACKING<br/>PX4 Offboard"]:::track
    TRACK -->|vision lost / timeout| COAST["COAST<br/>last velocity 0.10 s"]:::loss
    COAST -->|fresh valid observation| TRACK
    COAST -->|timeout| HOVER["HOVER_LOST<br/>detector/tracker stop<br/>zero stream"]:::loss
    TRACK -->|capture file caught| CAUGHT["CAUGHT<br/>detector/tracker stop<br/>request Position mode<br/>zero stream until confirm"]:::caught
    HOVER -->|capture file caught| CAUGHT
    CAUGHT -->|Position confirmed| IDLE
    HANDOFF -->|timeout / reject / init fail| STOP["STOP"]:::stop
    TRACK -->|cancel / manual / failsafe| STOP
    COAST -->|cancel / manual / failsafe| STOP
    HOVER -->|cancel / manual / failsafe| STOP
    CAUGHT -->|cancel / manual / failsafe| STOP
    ORBIT -->|turns complete / failsafe / cancel| STOP
    POSITION -->|failsafe / cancel| STOP
    STOP -->|Hold or RTL confirmed<br/>or Offboard exited| IDLE
```

### $\color{cyan}{\text{5.1 State အဓိပ္ပါယ်များ}}$

| State | တာဝန် / အပြုအမူ |
|---|---|
| `IDLE` | BYN Catch မလုပ်ဆောင်နေခြင်း; stream/detector မရှိ |
| `ORBIT_SEARCH` | `MAV_CMD_DO_ORBIT` ဖြင့် orbit; turn count ကို local bearing ဖြင့် စောင့်သည်; YOLO active |
| `POSITION_SEARCH` | Orbit မပို့; operator current mode ဖြင့် manual flight; YOLO active; mode changes ကို မကိုင်သည် |
| `CATCH_HANDOFF` | Tracker init/patch ပြီး seed velocity stream + 200 ms warmup + Offboard request |
| `CATCH_TRACKING` | Offboard တွင် PNG velocity/yaw-rate stream; observation fresh ရှိရမည် |
| `COAST` | Vision loss ဖြစ်ပြီး last velocity ကို 0.10 s ထိန်း; yaw_rate 0; fresh observation ပြန်ရလျှင် `CATCH_TRACKING` |
| `HOVER_LOST` | Offboard zero stream; detector/tracker/overlay ရပ်; automatic recovery/Orbit/yaw search မရှိ; failsafe timer ဆက် |
| `CAUGHT` | Ground-truth capture; `caught=true`; detector/tracker/guidance ရပ်; CSV save/stops; `Position` mode request; confirm မရမချင်း zero stream; confirm ရလျှင် `IDLE` သို့ ပြန်ပြီး manual control |
| `STOP` | Hold/RTL transition စောင့်; stream ရှိလျှင် zero stream ကို confirm အထိ ဆက်; confirm ပြီးမှ `IDLE` |

### $\color{cyan}{\text{5.2 Start / Cancel / Failsafe}}$

- `canActivate()` သည် `!_running`, active vehicle ရှိ, vehicle flying ဖြစ်,
  `supportsGuidedVelocityControl()` true ဖြစ်မှ true ပြန်သည်
- `start()` သည် Confirm ပြီးမှသာ ခေါ်သည်; `positionSearch` မဟုတ်လျှင်
  center/altitude validate ပြီး `guidedModeOrbit()` ခေါ်သည်
- Orbit turns ပြည့်လျှင် `_finishAndRtl()` → `STOP` → RTL
- `cancel()` သည် Hold path သို့ သွားသည်; `POSITION_SEARCH` cancel တွင်
  current flight mode ကို မပြောင်းပါ
- Failsafe timeout တွင် RTL path; vehicle flying မဟုတ်တော့လျှင် cancel/Hold path
- `_onVehicleFlightModeChanged()` သည် `POSITION_SEARCH` တွင် mode changes ကို
  လျစ်လျူရှုသည်; `ORBIT_SEARCH` တွင် Hold ဖြစ်လျှင် manual stop; `CAUGHT` တွင်
  Offboard မဟုတ်သော mode (ဥပမာ Position) ရောက်လျှင် stream/cleanup လုပ်ပြီး
  `IDLE` သို့ ပြန်သည်; အခြား state များတွင် Offboard/guided active မဟုတ်လျှင်
  manual stop/Hold cleanup

**Stop / RTL transition table**

| ဖြစ်ရပ် | BYN Catch State | Stream/PNG အခြေအနေ | နောက်ဆုံး Mode |
|---|---|---|---|
| Ground-truth caught | `CAUGHT` → `IDLE` | PNG/guidance ရပ်; auto `Position` request; confirm မရမချင်း zero stream; CSV `caught=1` save/stops | `Position` manual control |
| Offboard အတွင်း Cancel / Manual Stop | `STOP` → `IDLE` | `STOP` တွင် zero stream ဆက်; Hold confirm (သို့မဟုတ် Offboard မှထွက်ကြောင်း confirm) ပြီးမှ stream ရပ်ပြီး cleanup | Hold |
| Catch အတွင်း Hold ကို manual ရွေးခြင်း | `IDLE` (stream ချက်ချင်းရပ်) | `_onVehicleFlightModeChanged` က Hold တွေ့လျှင် stream ရပ်ပြီး cleanup | Hold |
| Failsafe timeout (default 10 min) | `STOP` → `IDLE` | Stream ရှိလျှင် zero stream ကို RTL confirm အထိ ဆက်; ပြီးမှ stream ရပ် | Return (RTL; Smart RTL ရှိလျှင် ရွေး) |
| Orbit search turns ပြည့်ခြင်း | `STOP` → `IDLE` | Stream မရှိသေးလျှင် RTL request ပြီး cleanup; ရှိနေလျှင် confirm အထိ zero stream | Return (RTL) |
| Handoff Offboard timeout/reject / tracker init fail | `STOP` → `IDLE` | Stream ရှိလျှင် zero stream ဆက်ပြီး Hold confirm ပြီးမှ ရပ် | Hold |
| `ORBIT_SEARCH` Cancel | `STOP` → `IDLE` | Stream မရှိ; Hold request ပြီး cleanup | Hold |
| `POSITION_SEARCH` Cancel | `STOP` → `IDLE` | Stream မရှိ; flight mode မပြောင်းဘဲ cleanup | Operator current mode |
| `HOVER_LOST` မှ Cancel / Manual Stop | `STOP` → `IDLE` | Zero stream ကို Hold confirm ပြီးမှ ရပ် | Hold |

### $\color{cyan}{\text{5.3 State, PX4 Mode, Detector နှင့် Stream Mapping}}$

| BYN Catch State | PX4 Flight Mode | Detector / Overlay | Stream နှင့် PNG Command |
|---|---|---|---|
| `IDLE` | Operator ရဲ့ current mode | Off | Stream မရှိ; PNG မရှိ |
| `ORBIT_SEARCH` | `Orbit` | YOLO active; green boxes | PNG မရှိ; `MAV_CMD_DO_ORBIT` သာ |
| `POSITION_SEARCH` | Operator current mode | YOLO active; green boxes | PNG မရှိ; manual flight |
| `CATCH_HANDOFF` | Offboard မတည်မီ mode အတိုင်း | LightTracker active; red box | 25 Hz seed stream; 200 ms warmup |
| `CATCH_TRACKING` | **`Offboard`** | LightTracker active; red box | PNG command; control 200 Hz, guidance 40 Hz, stream 25 Hz |
| `COAST` | **`Offboard`** | LightTracker active | Last coast velocity 0.10 s; yaw 0; stream 25 Hz |
| `HOVER_LOST` | **`Offboard`** | Detector/tracker/overlay ရပ် | `(0,0,0,0)` stream 25 Hz; auto recovery/yaw search မရှိ |
| `CAUGHT` | **`Offboard` → `Position` request** | Detector/tracker/overlay ရပ် | PNG/guidance ရပ်; `Position` confirm မရမချင်း zero stream; confirm ရလျှင် stream ရပ် → `IDLE` |
| `STOP` | Hold/RTL request | Detector/overlay ရပ် | Stream ရှိလျှင် zero stream confirm အထိ; confirm ပြီးမှ `IDLE` |

---

## $\color{red}{\text{6. Handoff နှင့် Setpoint Stream}}$

### $\color{cyan}{\text{6.1 Handoff Timeline}}$

1. Green box click → `BynCatchStatus.beginTracking()` → tracker init exact frame
2. `BynCatchController` က `CATCH_HANDOFF` သို့ ပြောင်းပြီး `BynVehicleAdapter`
   နှင့် `VisionPngFollower` ကို ဖန်တီးသည်
3. `_streamTimer` (25 Hz) နှင့် `_controlTimer` (200 Hz) စတင်သည်;
   `_guidanceTimer` မစရသေးပါ
4. Stream သည် `BynVehicleAdapter::state()` မှ NED velocity ကို seed အဖြစ်
   ယူပြီး `yaw_rate = 0` ဖြင့် ပို့သည်
5. 200 ms ပြီးလျှင် `enterGuidedVelocityControl()` ခေါ်သည်; Offboard confirm
   မရသေးသရွေ့ seed stream ဆက်ပို့သည်
6. Offboard confirm ရလျှင် `CATCH_TRACKING` သို့ ပြောင်းပြီး `_guidanceTimer`
   စတင်သည်; `_blendStartedAt` မှစ၍ 0.4 s linear blend ဖြင့် seed velocity မှ
   follower output သို့ ကူးသည်

### $\color{cyan}{\text{6.2 Setpoint Blend}}$

```cpp
const double blend = std::clamp(elapsed / 0.4, 0.0, 1.0);
output.vx = (1.0 - blend) * seed.vx + blend * target.vx;
output.vy = (1.0 - blend) * seed.vy + blend * target.vy;
output.vz = (1.0 - blend) * seed.vz + blend * target.vz;
output.yaw_rate = blend * target.yaw_rate; // target yaw_rate = 0
```

- `CATCH_HANDOFF` အတွင်း seed velocity ကို vehicle velocity မှ ဆက်လက်
  update လုပ်သည်
- `HOVER_LOST`, `CAUGHT`, `STOP`, `ORBIT_SEARCH`, `POSITION_SEARCH`, `IDLE`
  state များတွင် output ကို `(0,0,0,0)` ထားသည်
- Stream သည် Offboard ထဲရှိနေစဉ် Hold/RTL confirm မရသေးခင် ရုတ်တရက်
  မရပ်ပါ

---

## $\color{red}{\text{7. Current PNG Configuration}}$

### $\color{cyan}{\text{7.1 QGC ဖက်မှ သတ်မှတ်သော Config}}$

`BynCatchController::buildVisionPngConfig()` မှ လက်ရှိ QGC PNG path တွင်
အသုံးပြုနေသော current values-

| Parameter | Value |
|---|---:|
| `image_width`, `image_height` | runtime `BynCatchStatus.frameWidth/Height` (fallback 640×480) |
| `principal_point_x/y` | `image_width/2`, `image_height/2` |
| `focal_length` | `image_height/2.0` (90° vertical FOV) |
| `camera_to_body` | `diag(1, -1, -1)` |
| `horizontal_speed` | `3.0` |
| `d_gain` | `1.0` |
| `z_vel_max_speed_up` | `2.0` |
| `z_vel_max_speed_down` | `1.5` |
| `control_vz_gain_1_p` | `0.0650` |
| `control_vz_gain_2_i` | `0.0005` |
| `control_vz_gain_3_d` | `0.0` |
| `rom_vz_complementary_pid_ratio` | `0.3` |
| `coast_thresh_timeout_seconds` | `0.10` |
| `detection_timeout_seconds` | `0.20` |
| `lost_thresh_timeout_seconds` | `1.0` |
| `approach_enabled` | `false` |
| `mpc_yawrate_auto_max` | `60.0` (validation/final clamp; yaw locked to 0) |
| `yaw_control_enabled` | `false` |
| `fov_guard_enabled` | `true` |
| `fov_guard_start_ratio` | `0.50` |
| `fov_guard_full_ratio` | `0.85` |
| `fov_guard_min_climb_scale` | `0.15` |
| `fov_guard_descent_start_ratio` | `0.25` |
| `fov_guard_max_descent_mps` | `0.5` |
| `terminal_climb_through_enabled` | `true` |
| `terminal_climb_through_width_ratio` | `0.15` (unconditional large box) |
| `terminal_climb_through_centered_width_ratio` | `0.08` (early centered box latch) |
| `terminal_climb_through_centered_error_ratio` | `0.50` (max ex/ey in half-image to latch) |
| `terminal_climb_through_center_full_ratio` | `0.40` (full climb inside this center error) |
| `terminal_climb_through_center_stop_ratio` | `0.75` (climb stops at/above this error) |
| `terminal_climb_through_saturation_ratio` | `0.90` (width+height full-frame stop) |
| `terminal_climb_through_min_climb_mps` | `1.0` |
| `stop_width_ratio` | `1.0` (demo; 0.25 latch disabled) |

မှတ်ချက်- အောက်ပါ fields များသည် `VisionPngConfig`/YAML/log တွင် ကျန်ရှိသော်လည်း
လက်ရှိ QGC PNG path ရဲ့ active control တွင် အသုံးမပြုတော့ပါ-

```text
N_png, position_mode_horizontal_speed, mpc_man_y_max,
kv, kz, k_ey, control_wz_gain_1_p, control_wz_gain_2_i, control_wz_gain_3_d,
p_gain_vx, i_gain_vx, d_gain_vx, yaw_rate_limit,
approach_bbox_width, approach_resume_bbox_width,
approach_resume_confirm_seconds, approach_kp, approach_max_speed,
approach_accel_limit, hybrid_blend_start_width, nn_residual_gain,
coast_thresh, lost_thresh, re_search_yaw_rate_after_track_lost_rd_per_sec,
return_home_timeout_seconds
```

- လက်ရှိ lead တွက်ချက်မှုသည် bounded LOS-rate formula (lead_time 0.15 s,
  max azimuth ±20°, elevation ±15°) ကို သုံးသည်
- `k_ey` FOV compensation block ကို comment ထားပြီး active FOV guard ကို သုံးသည်
- `approach_enabled=false` ဖြစ်သဖြင့် horizontal approach blend မလုပ်ပါ
- RL/BC policy disabled (`USE_GG_28_BC_STEP_7_MLP_V4_PPO=0`); guidance သည် PNG-only

### $\color{cyan}{\text{7.2 Follower YAML Config}}$

`myanmar_developer/byn_drone_follower/config/vision_png_params.yaml` မှ
current values (runtime loader အတွက် mirror)-

```text
focal_length: 240.0
image_width: 640
image_height: 480
N_png: 4.0
horizontal_speed: 3.0
position_mode_horizontal_speed: 3.0
d_gain: 1.0
z_vel_max_speed_up: 2.0
z_vel_max_speed_down: 1.5
mpc_yawrate_auto_max: 60.0
mpc_man_y_max: 150.0
kv: 2.0
kz: 2.0
control_wz_gain_1_p: 0.0040
control_wz_gain_2_i: 0.0005
control_wz_gain_3_d: 0.0
control_vz_gain_1_p: 0.0650
control_vz_gain_2_i: 0.0005
control_vz_gain_3_d: 0.0
p_gain_vx: 0.0400
i_gain_vx: 0.0001
d_gain_vx: 0.9000
k_ey: 0.012
rom_vz_complementary_pid_ratio: 0.3
coast_thresh: 30
lost_thresh: 90
coast_thresh_timeout_seconds: 0.10
lost_thresh_timeout_seconds: 1.0
detection_timeout_seconds: 0.20
re_search_yaw_rate_after_track_lost_rd_per_sec: 0.20
return_home_timeout_seconds: 120.0
approach_enabled: false
approach_bbox_width: 120.0
approach_resume_bbox_width: 110.0
approach_resume_confirm_seconds: 0.5
approach_kp: 1.0
approach_max_speed: 1.5
approach_accel_limit: 0.5
hybrid_blend_start_width: 40.0
nn_residual_gain: 1.0
yaw_rate_limit: 1.8
yaw_control_enabled: false
fov_guard_enabled: true
fov_guard_start_ratio: 0.50
fov_guard_full_ratio: 0.85
fov_guard_min_climb_scale: 0.15
fov_guard_descent_start_ratio: 0.25
fov_guard_max_descent_mps: 0.5
terminal_climb_through_enabled: true
terminal_climb_through_width_ratio: 0.15
terminal_climb_through_centered_width_ratio: 0.08
terminal_climb_through_centered_error_ratio: 0.50
terminal_climb_through_center_full_ratio: 0.40
terminal_climb_through_center_stop_ratio: 0.75
terminal_climb_through_saturation_ratio: 0.90
terminal_climb_through_min_climb_mps: 1.0
stop_width_ratio: 1.0
```

### $\color{cyan}{\text{7.3 Camera Config}}$

`myanmar_developer/byn_drone_follower/config/camera_params.yaml`-

- `focal_length: 240.0`, `image_width: 640`, `image_height: 480`
- `principal_point: [320.0, 240.0]`
- `camera_frame: cv`, `body_frame: px4_frd`
- `camera_to_body: [[1,0,0],[0,-1,0],[0,0,-1]]`
- `position_body_m: [0.0, 0.0, -0.435]` (current simulator centered camera)
- Hardware အတွက် comment တွင် forward offset `[0.85, 0.0, -0.435]` နှင့်
  range-based camera-offset correction ကို restore ရန် မှတ်တမ်းတင်ထားသည်

---

## $\color{red}{\text{8. PNG Algorithm အသေးစိတ်}}$

### $\color{cyan}{\text{8.1 Upward Camera Geometry}}$

QGC `buildVisionPngConfig()` သည် actual video frame size ကို အသုံးပြုသည်-

```cpp
config.image_width = frameWidth;
config.image_height = frameHeight;
config.principal_point_x = frameWidth / 2.0;
config.principal_point_y = frameHeight / 2.0;
config.focal_length = frameHeight / 2.0;  // 90 degree vertical FOV
config.camera_to_body << 1.0, 0.0, 0.0,
                         0.0, -1.0, 0.0,
                         0.0, 0.0, -1.0;
```

- 720×576 frame အတွက် `focal_length = 288`
- 640×480 frame အတွက် `focal_length = 240`
- CV camera frame: x right, y down, z optical forward
- Body frame: PX4 FRD (x forward, y right, z down)
- Camera optical axis သည် body-up ဖြစ်သည်

### $\color{cyan}{\text{8.2 Detection မှ Observation အထိ}}$

1. Search state တွင် YOLO (`conf_threshold=0.8`, `iou_threshold=0.45`,
   input `640×640`) ဖြင့် green detections ထုတ်သည်
2. Green box click တွင် exact frame cache (12 frames) ထဲက clicked frame
   snapshot နှင့် box ကို `LightTracker::init()` သို့ ပေးသည်
3. Tracking state တွင် YOLO မသုံးတော့ဘဲ LightTracker ကို frame တိုင်း
   `track()` လုပ်ပြီး adaptive gating ဖြင့် စစ်သည်
4. Valid box ကို `trackingObservation(sequence, box, lost, stampNs)` ဖြင့်
   `BynCatchStatus` သို့ ပို့သည်
5. `BynCatchController::_onStatusTrackingObservation()` က pixel box နှင့်
   steady-clock timestamp ကို `byn::DetectionObservation` အဖြစ် ပြောင်းပြီး
   latest-observation mailbox ထဲ ထည့်သည်
6. `VisionPngFollower::on_detection()` က invalid/future/stale/out-of-order
   timestamp များကို ငြင်းပယ်သည်

### $\color{cyan}{\text{8.3 Pixel Error နှင့် LOS Vector}}$

```cpp
ex_ = (detect_x_ + detect_w_ / 2.0) - cx_;
ey_ = (detect_y_ + detect_h_ / 2.0) - cy_;

Eigen::Vector3d Nt(ex_, ey_, config_.focal_length);
Eigen::Vector3d Nt_ned = aircraft_.body_to_ned * R_c2b_ * Nt;

double rxy = std::sqrt(Nt_ned.x() * Nt_ned.x() +
                      Nt_ned.y() * Nt_ned.y());
LOS_angle_v_ = std::atan2(Nt_ned.z(), rxy);
LOS_angle_z_ = std::atan2(Nt_ned.x(), Nt_ned.y());
```

- `aircraft_.body_to_ned` သည် `BynVehicleAdapter::state()` မှ roll/pitch/yaw
  facts ဖြင့် တွက်ထားသော FRD → NED rotation matrix ဖြစ်သည်
- `R_c2b_` သည် `camera_to_body` matrix ဖြစ်သည်

### $\color{cyan}{\text{8.4 Bounded LOS-Rate Lead}}$

```cpp
const bool los_changed = !png_initialized_ || Nt_ned != last_LOS_vec_;

const double guidance_dt = (!los_changed || los_guidance_update_at_ == TimePoint{})
    ? 0.0
    : std::clamp(elapsed_seconds, 0.0, 0.2);

constexpr double max_lead_z = M_PI / 9.0;   // ±20 degrees
constexpr double max_lead_v = M_PI / 12.0;  // ±15 degrees
constexpr double lead_time_s = 0.15;

const double los_rate_v = guidance_dt > 1e-4 ? diff_LOS_v / guidance_dt : 0.0;
const double los_rate_z = guidance_dt > 1e-4 ? diff_LOS_z / guidance_dt : 0.0;

const double lead_z = std::clamp(los_rate_z * lead_time_s,
                                 -max_lead_z, max_lead_z);
const double lead_v = std::clamp(los_rate_v * lead_time_s,
                                 -max_lead_v, max_lead_v);

d_v_angle_z_ = LOS_angle_z_ + lead_z;
d_v_angle_v_ = LOS_angle_v_ + lead_v;
d_v_angle_v_ = std::clamp(d_v_angle_v_, -M_PI / 4.0, M_PI / 4.0);
```

- LOS မပြောင်းသော frame မှာ `diff_LOS = 0` ဖြစ်ပြီး desired angle သည်
  current LOS ဖြစ်သည်
- `N_png`, `kv`, `kz` fields များသည် config/telemetry တွင် ကျန်ရှိသော်လည်း
  lead တွက်ချက်မှုသည် အထက်ပါ rate-based bounded formula ကို သုံးသည်

### $\color{cyan}{\text{8.5 Horizontal နှင့် Vertical Velocity Command}}$

```cpp
Eigen::Vector3d Vt(aircraft_.vx, aircraft_.vy, aircraft_.vz);

double d_v = Vt.norm() + config_.d_gain;
d_v = std::min(d_v, config_.horizontal_speed);
d_v = std::max(d_v, 2.0);

float png_vx_cmd = std::cos(d_v_angle_v_) * std::sin(d_v_angle_z_) * d_v;
float png_vy_cmd = std::cos(d_v_angle_v_) * std::cos(d_v_angle_z_) * d_v;
float png_vz_cmd = std::sin(d_v_angle_v_) * d_v;
```

Vertical PID complementary blend-

```cpp
const double ey_ned = (rxy > 1e-6 && std::isfinite(LOS_angle_v_))
    ? (config_.focal_length * std::tan(LOS_angle_v_))
    : ey_;
rom_vz_ = vz_inline_pid_control(ey_ned, dt);

last_vz_png_only_ =
    (1.0 - config_.rom_vz_complementary_pid_ratio) * png_vz_cmd;
last_vz_pid_correction_ =
    config_.rom_vz_complementary_pid_ratio * rom_vz_;
final_vz_cmd = last_vz_png_only_ + last_vz_pid_correction_;
```

- `rom_vz_complementary_pid_ratio = 0.3` (70% PNG + 30% PID)
- vertical limits: climb `2.0 m/s`, descent `1.5 m/s`

### $\color{cyan}{\text{8.6 Yaw Lock နှင့် FOV Guard}}$

Yaw lock-

```cpp
config.yaw_control_enabled = false;
```

- `update_yaw_pid()` သည် `d_yaw_ = 0.0` သတ်မှတ်ပြီး PID မတွက်ပါ
- `handle_intercept()` နှင့် `publish_velocity_setpoint()` သည်
  `yaw_rate = 0` ကို အတင်းထိန်းသည်
- Upward camera တွင် yaw rotation သည် optical axis ပတ်လည် image roll
  ဖြစ်သဖြင့် target ကို center ရွှေ့ပေးနိုင်ခြင်း မရှိပါ

FOV guard-

```cpp
config.fov_guard_enabled = true;
config.fov_guard_start_ratio = 0.50;
config.fov_guard_full_ratio = 0.85;
config.fov_guard_min_climb_scale = 0.15;
config.fov_guard_descent_start_ratio = 0.25;
config.fov_guard_max_descent_mps = 0.5;
```

```cpp
const double lateral_extent_ratio =
    (std::abs(ex_) + detect_w_ * 0.5) / half_width;
const double vertical_extent_ratio =
    (std::abs(ey_) + detect_h_ * 0.5) / half_height;
const double guard_ratio =
    std::max(lateral_extent_ratio, vertical_extent_ratio);

if (guard_ratio > fov_guard_start_ratio) {
    const double t = std::clamp(
        (guard_ratio - fov_guard_start_ratio) /
            (fov_guard_full_ratio - fov_guard_start_ratio),
        0.0, 1.0);
    fov_guard_scale = 1.0 -
        t * (1.0 - fov_guard_min_climb_scale);
}

if (final_vz_cmd < 0.0f) {
    final_vz_cmd *= static_cast<float>(fov_guard_scale);
}

const double vertical_center_ratio = std::abs(ey_) / half_height;
if (vertical_center_ratio > fov_guard_descent_start_ratio) {
    const double t_down = std::clamp(
        (vertical_center_ratio - fov_guard_descent_start_ratio) /
            (1.0 - fov_guard_descent_start_ratio),
        0.0, 1.0);
    const float descent_bias =
        t_down * fov_guard_max_descent_mps;
    final_vz_cmd = std::max(final_vz_cmd, descent_bias);
}
```

- Bbox half-extent ကိုပါ ထည့်တွက်သဖြင့် target ကြီးလာချိန် edge မထိမီ guard
  စောစောဖွင့်သည်
- `abs(ey_)` ကို သုံးသဖြင့် top/bottom နှစ်ဖက်လုံး ကာကွယ်သည်
- Guard က climb (`final_vz_cmd < 0`) ကိုသာ လျှော့သည်; `fov_guard_scale` ကို
  CSV နှင့် telemetry တွင် မြင်ရသည်

Terminal climb-through (close target)-

```cpp
config.terminal_climb_through_enabled = true;
config.terminal_climb_through_width_ratio = 0.15;
config.terminal_climb_through_centered_width_ratio = 0.08;
config.terminal_climb_through_centered_error_ratio = 0.50;
config.terminal_climb_through_center_full_ratio = 0.40;
config.terminal_climb_through_center_stop_ratio = 0.75;
config.terminal_climb_through_saturation_ratio = 0.90;
config.terminal_climb_through_min_climb_mps = 1.0;
```

```cpp
const bool large_box = bbox_width_ratio >=
    config_.terminal_climb_through_width_ratio;
const bool centered_close = bbox_width_ratio >=
        config_.terminal_climb_through_centered_width_ratio &&
    lateral_error_ratio <= config_.terminal_climb_through_centered_error_ratio &&
    vertical_error_ratio <= config_.terminal_climb_through_centered_error_ratio;
if (large_box || centered_close) {
    capture_climb_latched_ = true;  // commit until session ends
}
const bool terminal_climb_through =
    config_.terminal_climb_through_enabled && detect_w_ > 0 &&
    capture_climb_latched_;

// In terminal climb-through FOV guard climb scaling and descent bias are
// skipped; vertical climb is governed by center error and frame saturation.

const double center_error_ratio =
    std::max(lateral_error_ratio, vertical_error_ratio);
double center_scale = 0.0;
if (!frame_saturated) {
    if (center_error_ratio <= center_full_ratio) {
        center_scale = 1.0;
    } else if (center_error_ratio < center_stop_ratio) {
        center_scale = (center_stop_ratio - center_error_ratio) /
            (center_stop_ratio - center_full_ratio);
    }
}
final_vz_cmd = std::min(final_vz_cmd, 0.0f);
const float min_climb = terminal_min_climb * center_scale;
if (center_scale >= 1.0 - 1e-6) {
    final_vz_cmd = std::min(final_vz_cmd, -min_climb);  // allow up to PNG max
} else {
    final_vz_cmd = std::max(final_vz_cmd, -min_climb);  // cap when off-center
}
```

- Bbox width >= 15% image width (unconditional) **သို့မဟုတ်** bbox width >= 8%
  နှင့် `|ex|`/`|ey|` သည် half-image ရဲ့ 50% အတွင်း ရှိလျှင်
  `capture_climb_latched_` ကို latched လုပ်ပြီး target ကို မလွတ်မချင်း
  climb-through ကို ဆက်ထားသည်
- Latched ဖြစ်လျှင် FOV guard ရဲ့ descent bias/climb scaling ကို မသုံးတော့ဘဲ
  center error (`max(|ex|/halfW, |ey|/halfH)`) ဖြင့် climb ကို ထိန်းသည်;
  `<= 0.40` ဆိုရင် PNG climb အမြန်ဆုံးကို ခွင့်ပြုပြီး အနည်းဆုံး
  `1.0 m/s`၊ `0.75` နားရောက်လျှင် climb ရပ်သည်; descent မလုပ်ပါ
- Bbox သည် width နှင့် height နှစ်ခုလုံး `0.90` ကျော် full-frame ဖြစ်လျှင်
  ယုံကြည်ရသော center မရှိတော့သဖြင့် climb ကို ရပ်သည် (runaway climb ကာကွယ်)
- Off-center ဖြစ်ချိန် climb ကို လျှော့/ရပ်ထားသဖြင့် horizontal PNG က target ကို
  ပြန်ဗဟိုချနိုင်ပြီး capture frame ရဲ့ အပေါ်ဘက်တံတားပေါ် တင်မနေစေရန် ရည်ရွယ်သည်

### $\color{cyan}{\text{8.7 Altitude Latch, Approach, RL နှင့် First Tick}}$

- Altitude latch logic ရှိသည် (`bbox_width >= stop_width_ratio * image_width`
  ဖြစ်လျှင် `vz = 0` latch); follower default `0.25` ဖြစ်သော်လည်း QGC demo
  config တွင် `stop_width_ratio = 1.0` ထားသဖြင့် latch မဖွင့်ပါ
- `approach_enabled = false` — horizontal approach blend မသုံးပါ
- `USE_GG_28_BC_STEP_7_MLP_V4_PPO = 0` — RL/BC disabled; PNG-only
- `png_initialized_ == false` ဖြစ်နေစဉ် default `d_v = 2` ကို မပို့ဘဲ
  `(0,0,0,0)` ပို့သည်

### $\color{cyan}{\text{8.8 PNG Algorithm Flow — Color Mermaid}}$

```mermaid
flowchart TD
    classDef input fill:#1565C0,stroke:#0D47A1,color:#FFFFFF,stroke-width:2px;
    classDef calc fill:#00838F,stroke:#005662,color:#FFFFFF,stroke-width:2px;
    classDef gate fill:#F9A825,stroke:#F57F17,color:#000000,stroke-width:2px;
    classDef guard fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef output fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;

    A["Clicked green box<br/>exact frame snapshot"]:::input --> B["LightTracker<br/>track each frame"]:::calc
    B --> C["Adaptive gating<br/>out_of_bounds, near_edge,<br/>center_jump, size_jump"]:::gate
    C -- rejected --> L["lost=true<br/>controller COAST"]:::stop
    C -- accepted --> D["Observation<br/>pixel box + timestamp"]:::input
    D --> E["guidance_tick<br/>ex, ey, Nt, Nt_ned"]:::calc
    E --> F["LOS angles<br/>LOS_v, LOS_z"]:::calc
    F --> G["Bounded LOS-rate lead<br/>lead_time 0.15 s<br/>azimuth ±20°, elevation ±15°"]:::calc
    G --> H["d_v_angle = LOS + lead"]:::calc
    H --> I["control_tick<br/>d_v = clamp(|Vt| + 1, 2, 3)"]:::calc
    I --> J["png_vx, png_vy, png_vz<br/>vertical clamp ±2.0/1.5"]:::calc
    J --> K["Vertical PID<br/>70 percent PNG + 30 percent PID"]:::calc
    K --> M["Yaw lock<br/>yaw_rate = 0"]:::guard
    M --> N["FOV guard<br/>climb scale + descent bias"]:::guard
    N --> N2["Terminal climb-through latch<br/>bbox >= 15% OR<br/>bbox >= 8% + centered<br/>center-scaled climb<br/>full<=0.40 stop>=0.75<br/>full-frame saturation stop"]:::guard
    N2 --> O["Terminal latch check<br/>stop_width_ratio = 1.0 demo"]:::gate
    O --> P["Publish velocity setpoint<br/>control 200 Hz"]:::output
    P --> Q["Controller stream<br/>blend 0.4 s → 25 Hz setpoint"]:::output
    Q --> R{"Fresh target and<br/>within 0.20 s?"}:::gate
    R -- Yes --> E
    R -- No --> L
```

---

## $\color{red}{\text{9. Detection, LightTracker နှင့် Adaptive Gating}}$

### $\color{cyan}{\text{9.1 Detector Settings}}$

- YOLO model: `mujoco_drone.onnx`
- `conf_threshold = 0.8f`
- `iou_threshold = 0.45f`
- input `640 × 640`
- model path resolution: `BYN_DRONE_DETECTOR_MODEL_PATH` env → build-time
  default → app-relative candidates → cwd candidates
- LightTracker model dir resolution: `BYN_LIGHT_TRACKER_MODEL_DIR` env →
  build-time default → sibling `../light_track` → app-relative candidates
- LightTracker files: `lighttrack_init.onnx`, `lighttrack_update.onnx`

YOLO filter logic (`yolo_detector.cpp`)-

```cpp
if (obj_conf < config_.confThreshold) continue;
...
float score = obj_conf * max_cls_score;
if (score < config_.confThreshold) continue;
```

- `conf_threshold = 0.8` သည် `obj_conf` နှင့် `score` နှစ်ခုလုံးကို စစ်သည်
- LightTracker ၏ `score` (`[BYN][LIGHT_TRACKER] track ... score=...`) သည်
  YOLO confidence threshold နှင့် သီးခြားဖြစ်သည်

### $\color{cyan}{\text{9.2 Adaptive Gating အကြောင်း}}$

**Gating** ဆိုတာက tracker က ထုတ်ပေးလိုက်တဲ့ box တစ်ခုကို controller
နှင့် PNG guidance ဆီ တိုက်ရိုက်မပို့ဘဲ အရင်စစ်ဆေးတဲ့ geometric validity
filter ဖြစ်သည်။ Tracker score က `0.999` ဖြစ်နေတာနဲ့ box က တကယ့် target
ဖြစ်တယ်လို့ မသေချာပါ — cloud/background ပေါ်မှာ score မြင့်နေတဲ့ box ကြီးတွေ
ထွက်နိုင်သည်။

**Adaptive gating** ဆိုတာက threshold များကို fixed value မထားဘဲ box ရဲ့
အရွယ်အစားနှင့် image size ပေါ် မူတည်ပြီး ပြောင်းလဲတွက်ချက်တာပါ။
Target နီးလာလေ bbox ကြီးလာလေ center နှင့် size က ပိုပြီးရွေ့နိုင်တယ်။

| Check | စစ်ဆေးတာ | Reject reason |
|---|---|---|
| `out_of_bounds` | Box က image ပြင်ဘက်ထွက်နေလား / center image ထဲရှိလား | `out_of_bounds` |
| `near_edge` | Small box က frame edge margin ထဲကပ်နေလား | `near_edge` |
| `center_jump` | ယခင် accepted center နဲ့ ရုတ်တရက်ခုန်သွားလား | `center_jump` |
| `size_jump` | Box width/height ရုတ်တရက်ကြီး/ငယ်သွားလား | `size_jump` |

### $\color{cyan}{\text{9.3 Adaptive Gating Rule နှင့် Code}}$

`BynDroneDetector.cc` တွင် LightTracker raw box ကို adaptive geometry checks
လုပ်သည်-

```cpp
const bool rawLost =
    _tracker->lost() || !std::isfinite(score) || score <= 0.0f;

const bool largeBox = w >= width * 0.15 || h >= height * 0.15;
const int maxBoxDim = std::max({w, h, previousW, previousH});
const int marginX = std::max(2, static_cast<int>(std::lround(width * 0.01)));
const int marginY = std::max(2, static_cast<int>(std::lround(height * 0.01)));
const int overflowX = largeBox
    ? std::max(4, static_cast<int>(std::lround(w * 0.15))) : marginX;
const int overflowY = largeBox
    ? std::max(4, static_cast<int>(std::lround(h * 0.15))) : marginY;

const double maxCenterJump = largeBox
    ? std::max(70.0, static_cast<double>(maxBoxDim))
    : std::max(70.0, 0.10 * std::max(width, height));
const double maxSizeRatio = largeBox ? 2.2 : 1.6;

const bool centerInside =
    pos.x >= 0 && pos.x <= width && pos.y >= 0 && pos.y <= height;

if (!centerInside || x < -overflowX || y < -overflowY ||
    x + w > width + overflowX || y + h > height + overflowY) {
    lost = true;
    rejectReason = "out_of_bounds";
} else if (!largeBox &&
           (x <= marginX || y <= marginY ||
            x + w >= width - marginX || y + h >= height - marginY)) {
    lost = true;
    rejectReason = "near_edge";
} else if (_hasLastTrackedBox) {
    // centerJump, maxCenterJump and size ratio checks
    ...
}
```

| Check | Small/Far Box | Large/Close Box |
|---|---|---|
| `out_of_bounds` | 1% image margin | box dimension 15% overflow; center image ထဲရှိရမည် |
| `near_edge` | 1% image margin | မစစ်တော့ပါ |
| `center_jump` | `max(70 px, 10% max image)` | `max(70 px, maxBoxDim)` |
| `size_jump` | `1.6×` | `2.2×` |

- Gating reject လုပ်လျှင် `trackingUpdated()` ကို `lost=true` ဖြင့် ပို့သည်
- Debug log: `[BYN][LIGHT_TRACKER] track frame=... box=... score=... lost=... reason=...`
- Tracking stop/reset: `stopTracking()`, `HoverLost`, `Caught`, `STOP` တွင်
  tracker ရပ်ပြီး overlay/detections ကို ရှင်းသည်

### $\color{cyan}{\text{9.4 Adaptive Gating Flow — Color Mermaid}}$

```mermaid
flowchart TD
    classDef raw fill:#1565C0,stroke:#0D47A1,color:#FFFFFF,stroke-width:2px;
    classDef check fill:#F9A825,stroke:#F57F17,color:#000000,stroke-width:2px;
    classDef pass fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef reject fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;
    classDef large fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef small fill:#00838F,stroke:#005662,color:#FFFFFF,stroke-width:2px;

    A["LightTracker raw box<br/>pos, size, score"]:::raw --> B{"rawLost<br/>lost or score <= 0?"}:::check
    B -- Yes --> R1["emit lost=true"]:::reject
    B -- No --> C{"largeBox?<br/>w >= 15% W or<br/>h >= 15% H"}:::check
    C -- Yes --> L["Adaptive thresholds<br/>overflow 15% box<br/>near_edge skipped<br/>jump <= maxBoxDim<br/>size ratio <= 2.2"]:::large
    C -- No --> S["Strict thresholds<br/>margin 1% image<br/>near_edge active<br/>jump <= 10% image<br/>size ratio <= 1.6"]:::small

    L --> D{"centerInside and<br/>within overflow?"}:::check
    S --> D
    D -- No --> R2["lost reason=out_of_bounds"]:::reject
    D -- Yes --> E{"near_edge?<br/>small box only"}:::check
    E -- Yes --> R3["lost reason=near_edge"]:::reject
    E -- No --> F{"centerJump too large?"}:::check
    F -- Yes --> R4["lost reason=center_jump"]:::reject
    F -- No --> G{"size ratio too large?"}:::check
    G -- Yes --> R5["lost reason=size_jump"]:::reject
    G -- No --> H["Accept box<br/>emit trackingUpdated<br/>lost=false"]:::pass
```

---

## $\color{red}{\text{10. Ground Truth Capture, CAUGHT နှင့် CSV Logging}}$

### $\color{cyan}{\text{10.1 Simulator Capture Zone}}$

`runner_drone.py`-

```python
def capture_relative_position(self):
    catcher_pos, catcher_rot = self._catcher_pose()
    if catcher_pos is None:
        return None
    return catcher_rot.T @ (self.position - catcher_pos)
```

Capture condition-

```text
abs(rel_x) <= 0.70
abs(rel_y) <= 0.70
-1.00 <= rel_z <= -0.30
```

Capture ဖြစ်လျှင် runner ကို catcher အောက် attach လုပ်ပြီး
`[runner] ... captured by capture_drone` ထုတ်သည်။

### $\color{cyan}{\text{10.2 Capture State File နှင့် Polling}}$

`SITLTransport` သည် capture state ကို JSON ဖြင့် ရေးသည်-

```text
default path: /tmp/byn_catch_capture.json
env: BYN_CATCH_CAPTURE_FILE
CLI: --capture-file
```

```json
{"caught": true, "body": "runner_drone_6", "time_s": 59.128,
 "captured_bodies": ["runner_drone_6"]}
```

- Simulator စတင်ချိန် ပထမ runner step တွင် `caught: false` ဖြင့် reset ရေးသည်
- `BynCatchController` သည် `_captureTimer` (100 ms) ဖြင့် poll လုပ်သည်
- File mtime/size ပြောင်းလဲမှရှိမှ JSON parse လုပ်သည်
- `caught: true` ရလျှင် `_handleCaught(bodyName, simTimeSec)` ခေါ်သည်

### $\color{cyan}{\text{10.3 CAUGHT အပြုအမူ}}$

`_handleCaught()`-

1. `_caught = true`, `caughtChanged`, `BynCatchStatus::setCaught(true)`
2. နောက်ဆုံး row ကို `caught=1`, `caught_time_s=...` ဖြင့် အမြဲ ရေးပြီး
   `reason=caught` save/stops; `HOVER_LOST` ပြီးမှ capture ဖြစ်လည်း CSV ကို
   ထို state အတွင်း ဆက်ဖွင့်ထားသဖြင့် row မပျောက်ပါ; tracking မစသေးဘဲ
   catch ဖြစ်လျှင် row တစ်ခုတည်းပါသော CSV အသစ် ဖွင့်ရေးသည်
3. `_captureTimer`, `_controlTimer`, `_guidanceTimer` ရပ်; mailbox ရှင်း
4. `BynCatchStatus::setRunning(false)` ခေါ်ပြီး detector/tracker/overlay ရပ်
5. State `CAUGHT`; `_streamTimer` ဆက်၍ `(0,0,0,0)` stream ပို့
6. Controller က `_requestPositionMode(vehicle)` ဖြင့် `Position` mode ကို
   request လုပ်သည်
7. Vehicle mode `Position` ဖြစ်လာလျှင် stream ရပ်၊ cleanup လုပ်ပြီး `IDLE`
   သို့ ပြန်ကာ operator ကိုယ်တိုင် manual control လုပ်နိုင်သည်
8. `start()` သို့မဟုတ် `_cleanup()` တွင် `caught=false` reset

### $\color{cyan}{\text{10.4 Capture Debug Log}}$

`SITLTransport` သည် runner အနီးဆုံး catcher နှင့် 3 m အတွင်းရောက်လျှင်
0.25 s တစ်ခါ ထုတ်သည်; capture ဖြစ်ပြီးနောက် ထပ်မထုတ်တော့ပါ-

```text
[capture-debug] t=58.924 body=runner_drone_6 rel=(0.61,-0.62,-0.25) dist=0.90
[runner] runner_drone_6 captured by capture_drone
[capture] ground-truth runner_drone_6 captured at t=59.128s
```

### $\color{cyan}{\text{10.5 CSV Columns}}$

CSV logging သည် `QGC_BYN_CSV_LOG` CMake option (default `ON`, compile definition
`#ifdef QGC_BYN_CSV_LOG`) ဖြင့် run သည်။ `QGC_ROM_DEBUG` နှင့် မသက်ဆိုင်ဘဲ
`-DQGC_BYN_CSV_LOG=OFF` ဖြင့် သီးခြားပိတ်နိုင်သည်။ File path default သည်
current working directory ဖြစ်ပြီး `BYN_PNG_CSV_DIR` ဖြင့် ပြောင်းနိုင်သည်။
File name format: `byn_png_yyyyMMdd_HHmmss_zzz.csv`။

CSV 46 columns-

```text
time_s, frame_seq, state, flight_mode,
bbox_found, bbox_lost,
bbox_x_px, bbox_y_px, bbox_w_px, bbox_h_px, image_w, image_h,
bbox_w_ratio, bbox_h_ratio, tracker_confidence,
obs_age_ms, obs_fresh,
roll_rad, pitch_rad, yaw_rad,
vehicle_vx, vehicle_vy, vehicle_vz, vehicle_z_m, vehicle_vel_valid,
ex_px, ey_px, los_v, los_z, desired_v, desired_z,
png_vx, png_vy, png_vz, png_yaw_rate,
vz_png_only, vz_pid_correction, vz_latch,
sent_vx, sent_vy, sent_vz, sent_yaw_rate, blend,
caught, caught_time_s, fov_guard_scale
```

CSV lifecycle-

- `CATCH_TRACKING` / `COAST` state ထဲ stream tick တစ်ခုစီမှာ row ရေးသည်
- `COAST → HOVER_LOST` တွင် CSV ကို မပိတ်ဘဲ ဆက်ဖွင့်ထားသည်; capture poll
  ဆက်အလုပ်လုပ်နေသဖြင့် late ground-truth capture ရလျှင် `caught=1` row ရေးနိုင်သည်
- stop/cancel/cleanup/destructor သို့ ထွက်လျှင် save/stop
- `CAUGHT` ဖြစ်လျှင် final row ကို `caught=1` ဖြင့် အမြဲ ရေးပြီး
  `reason=caught` save/stop; CSV မဖွင့်ရသေးလျှင် `caught=1` row တစ်ခုပါသော
  CSV အသစ်ကို ဖွင့်ရေးသည်

### $\color{cyan}{\text{10.6 Debug Log Prefixes}}$

| Prefix | Component |
|---|---|
| `[BYN][DETECTOR]` | YOLO detector model/detect/publish |
| `[BYN][LIGHT_TRACKER]` | LightTracker startTrack/init/track/lost/reason |
| `[BYN][FOLLOWER][PNG]` | PNG init/guidance/detection/output/publish/csv |
| `[BYN][FOLLOWER][RL]` | RL policy disabled/enabled status |
| `[BYN][CATCH]` | Controller start/state/status/handoff/stream freq/caught/stop |
| `[BYN][VIDEO]` | Video sink bind/clear/worker frame |
| `[capture-debug]` | Simulator runner-to-catcher relative position |
| `[capture]` | Ground-truth capture file write |
| `[runner]` | Runner capture/attach event |

High-frequency per-tick logs (`DETECTION_DEBUG`, `TARGET_LOST_DEBUG`,
`Vz_PID_DEBUG`, per-tick `HOVER_LOST`/`DONE` logs) ကို ပိတ်ထားသည်။

### $\color{cyan}{\text{10.7 Capture Flow — Color Mermaid}}$

```mermaid
sequenceDiagram
    autonumber
    participant LT as LightTracker
    participant D as BynDroneDetector
    participant G as Adaptive Gating
    participant C as BynCatchController
    participant P as VisionPngFollower
    participant V as PX4 Offboard
    participant S as Sim SITLTransport
    participant F as Capture State File
    participant CSV as CSV File

    LT->>D: raw box pos, size, score
    D->>G: geometric validation
    alt rejected
        G-->>C: trackingObservation lost=true
        C->>C: state COAST → HOVER_LOST
    else accepted
        G-->>C: trackingObservation lost=false
        C->>P: on_detection + control_tick
        P->>C: velocity setpoint yaw_rate=0
        C->>V: 25 Hz SET_POSITION_TARGET_LOCAL_NED
        S->>F: runner captured → caught=true
        C->>F: 100 ms poll
        F-->>C: caught=true, body, time_s
        C->>CSV: final rows with caught=1 saved reason=caught
        C->>C: _handleCaught → CAUGHT; stop guidance/control timers
        C->>V: zero velocity until Position confirm
        C->>V: request Position mode
        V-->>C: flightMode = Position
        C->>C: stop stream + cleanup → IDLE
    end
```

---

## $\color{red}{\text{11. Operator Workflow နှင့် Verification}}$

### $\color{cyan}{\text{11.1 Confirm Dialog Defaults}}$

`BynCatchConfirmDialog.qml`-

- Orbit radius: `200 m`
- Turns: `1`
- Orbit speed: `1 m/s` (controller default)
- Failsafe timeout: `10 min`
- Position search checkbox: `Position search (manual flight, no orbit)`, default **checked**
- Confirm နှိပ်မှသာ `start()` ခေါ်သည်
- Orbit estimated time သည် failsafe timeout ထက်ကျော်လျှင် warning ပြသည်

### $\color{cyan}{\text{11.2 Operator Flow}}$

1. Vehicle flying ဖြစ်ပြီး guided velocity control support ရှိရမည်
2. BYN Catch ရွေးပြီး Confirm လုပ်သည်
3. Orbit search သို့မဟုတ် Position search တွင် green boxes ကြည့်သည်
4. Target box ကို click လုပ်သည်; box က image edge နဲ့ ကပ်နေတဲ့ box ကို
   မရွေးဘဲ frame အတွင်းပိုင်းရှိ target ကို ရွေးသင့်သည်
5. Box က red ဖြစ်သွားပြီး `CATCH_HANDOFF` → `CATCH_TRACKING` သို့ ရောက်သည်
6. Capture ဖြစ်လျှင် toolbar label `BYN Catch CAUGHT` ပြပြီး state `CAUGHT`
   ဖြစ်သည်; controller က `Position` mode ကို auto request လုပ်သည်
7. `Position` mode confirm ရလျှင် stream ရပ်ပြီး `IDLE` သို့ ပြန်ကာ
   `CAUGHT` label ပျောက်သွားပြီး operator ကိုယ်တိုင် Position mode ဖြင့်
   မောင်းနိုင်သည်; confirm မရသေးမီ Offboard `(0,0,0,0)` stream ဆက်ပို့သည်

### $\color{cyan}{\text{11.3 Verification Checklist}}$

- Rebuild log တွင်-
  ```text
  [BYN][DETECTOR] model loaded ... conf_threshold=0.8 iou_threshold=0.45 input=640x640
  [BYN][FOLLOWER][PNG] init ... yaw_control=0 fov_guard=1 terminal_climb_through=1 terminal_climb_width_ratio=0.15 terminal_centered_width_ratio=0.08 terminal_centered_error_ratio=0.5 terminal_center_full_ratio=0.4 terminal_center_stop_ratio=0.75 terminal_saturation_ratio=0.9 terminal_min_climb=1.0 stop_width_ratio=1.0
  ```
- CSV ထဲတွင်-
  - `sent_yaw_rate = 0` row အားလုံး
  - `fov_guard_scale` က target off-center ဖြစ်ချိန် `< 1`
  - `caught=1`, `caught_time_s` နှင့် final row တွင် `caught` ပါခြင်း
- Log ထဲတွင်-
  - `[BYN][CATCH] ground truth caught body="..." sim_time_s=... state=...`
  - `[BYN][FOLLOWER][PNG] csv saved path="..." rows=... error=0 reason=caught`
  - `[BYN][CATCH] state=CAUGHT`
- Gating reject ဖြစ်လျှင် `reason=out_of_bounds|near_edge|center_jump|size_jump`
  ကို `[BYN][LIGHT_TRACKER]` log မှာ စစ်ပါ
- Capture မဖြစ်မီ `[capture-debug]` ရဲ့ `rel=(x,y,z)` ကို စစ်ပါ
  (capture ဖြစ်ပြီးနောက် `[capture-debug]` ထပ်မထုတ်တော့ပါ)
- Capture zone သည် `abs(rel_x) <= 0.70`, `abs(rel_y) <= 0.70`,
  `-1.00 <= rel_z <= -0.30`

---

## $\color{red}{\text{12. မေးခွန်းများနှင့် အဖြေများ}}$

### $\color{cyan}{\text{Q1 — Upward camera မှာ yaw ကို ဘာကြောင့် ပိတ်ထားတာလဲ}}$
`yaw_control_enabled = false` ဖြစ်သည်။ Upward camera optical axis သည်
body z နှင့် တူသောကြောင့် yaw rotation သည် image roll ဖြစ်ပြီး target ကို
center ရွှေ့ပေးနိုင်ခြင်း မရှိပါ။ `yaw_rate = 0` ထားပြီး horizontal velocity
ကို NED LOS vector မှ တွက်သည်။

### $\color{cyan}{\text{Q2 — Target ကြီးလာချိန် Gating က ဘာကြောင့် မပစ်တော့တာလဲ}}$
`BynDroneDetector.cc` ရဲ့ adaptive gating သည် `w >= 15% W` သို့မဟုတ်
`h >= 15% H` ဖြစ်လျှင် `largeBox` ဟုသတ်မှတ်ပြီး near_edge ကို မစစ်တော့ဘဲ
out_of_bounds overflow 15% box အတွင်း၊ center jump `maxBoxDim` အတွင်း၊
size ratio `2.2×` အတွင်း လက်ခံသည်။

### $\color{cyan}{\text{Q3 — Catch ဖြစ်ကြောင်း Flag ကို ဘယ်လိုသိမလဲ}}$
Simulator capture file `/tmp/byn_catch_capture.json` (`BYN_CATCH_CAPTURE_FILE`)
တွင် `caught=true` ရေးသောအခါ QGC က 100 ms poll ဖြင့် ဖတ်ပြီး
`BynCatchController.caught` နှင့် `BynCatchStatus.caught` ကို `true` လုပ်သည်။
State က `CAUGHT` ဖြစ်ပြီး CSV final row တွင် `caught=1` ပါသည်။
ထို့နောက် controller က `Position` mode ကို request လုပ်ပြီး confirm ရလျှင်
stream ရပ်ကာ operator manual control အတွက် `IDLE` သို့ ပြန်သည်။

### $\color{cyan}{\text{Q4 — Vision loss ဖြစ်ရင် PNG command ဘယ်လိုပြီးဆုံးလဲ}}$
Observation မလာတာ `0.20 s` ကျော်လျှင် `COAST` သို့ ရောက်သည်;
`COAST` သည် last velocity ကို `0.10 s` ထိန်းပြီး yaw rate 0 ထားသည်။
ထိုအတွင်း fresh observation မရလျှင် `HOVER_LOST` ဖြစ်ပြီး detector/tracker/
overlay ရပ်၊ Offboard zero stream ဆက်ပို့သည်; automatic recovery/yaw search မရှိပါ။

### $\color{cyan}{\text{Q5 — 0.25 Altitude Latch က ဘာကြောင့် မဖွင့်တာလဲ}}$
Follower code တွင် `stop_width_ratio` latch logic ကျန်ရှိပြီး default `0.25`
ဖြစ်သည်။ သို့သော် QGC demo config နှင့် `vision_png_params.yaml` တွင်
`stop_width_ratio = 1.0` ထားသဖြင့် bbox width image width အပြည့်မရောက်မချင်း
vertical latch မဖွင့်ပါ။

### $\color{cyan}{\text{Q6 — CSV ကို ဘယ်အချိန်မှာ ရပ်ပြီး save လုပ်သလဲ}}$
CSV row များကို `CATCH_TRACKING`/`COAST` အတွင်းသာ ရေးသည်။ `COAST → HOVER_LOST`
ဖြစ်လျှင်လည်း CSV ကို မပိတ်ဘဲ ဆက်ဖွင့်ထားသည်။ `CAUGHT` ဖြစ်လျှင်
`caught=1` row ကို အမြဲ ရေးပြီး `reason=caught` save/stops; ထို့ကြောင့်
`HOVER_LOST` ပြီးမှ capture ဖြစ်သည့် run များတွင်လည်း final row တွင်
`caught=1` ပါသည်။ Stop/cancel state ထွက်လျှင် `reason=state_change`;
cleanup/destructor တွင် `reason=cleanup`/`destructor` ဖြင့် save/stops လုပ်သည်။
CSV logging သည် `QGC_BYN_CSV_LOG=ON` (default) ဖြင့်သာ run သည်။

### $\color{cyan}{\text{Q7 — Latch မဖွင့်ရင် Capture Zone ကို ဘယ်လိုစစ်မလဲ}}$
Simulator log ထဲက `[capture-debug] t=... body=... rel=(x,y,z) dist=...`
ကို ကြည့်ပါ။ Capture zone သည် `abs(rel_x) <= 0.70`,
`abs(rel_y) <= 0.70`, `-1.00 <= rel_z <= -0.30` ဖြစ်သည်။
Capture ဖြစ်သွားလျှင် `[capture] ground-truth ... captured at ...`
နှင့် QGC log `ground truth caught body="..."` ထွက်မည်။

### $\color{cyan}{\text{Q8 — YOLO Threshold နှင့် LightTracker Score ဘယ်လိုကွဲသလဲ}}$
YOLO ကို `conf_threshold=0.8f`, `iou_threshold=0.45f`, input `640×640` ဖြင့်
run သည်။ `yolo_detector.cpp` သည် `obj_conf` နှင့်
`score = obj_conf * max_cls_score` နှစ်ခုလုံးကို `confThreshold` နှင့်
နှိုင်းယှဉ်သည်။ LightTracker ၏ `score=...` သည် သီးခြားဖြစ်ပြီး click
ပြီးနောက် YOLO `0.8` threshold က tracker output ကို မစစ်ပါ။
Rebuild log တွင် `[BYN][DETECTOR] model loaded ... conf_threshold=0.8
iou_threshold=0.45 input=640x640` ပေါ်မည်။

### $\color{cyan}{\text{Q9 — Edge ထိထားတဲ့ Target ကို ဘာကြောင့် မရွေးသင့်တာလဲ}}$
Frame edge ကို ထိထားတဲ့ box ကို click လုပ်လျှင် LightTracker init ပြီး
နောက်ပိုင်း box က `near_edge` margin ထဲ ရောက်နေတာကြောင့် ချက်ချင်း
`lost=true` ဖြစ်နိုင်သည်။ ထို့ကြောင့် `BynDroneDetectionsOverlay.qml` က
frame dimension ရဲ့ 1% (minimum 2 px) margin အတွင်း ထိထားသော box ကို
click လုပ်လျှင် warning dialog ပြပြီး `beginTracking()` ကို မခေါ်ဘဲ
reject လုပ်သည်။ Green detection များနှင့် gating condition များကို
မပြောင်းထားပါ; frame အတွင်းပိုင်းရှိ box ကိုသာ ရွေးနိုင်သည်။

### $\color{cyan}{\text{Q10 — Target နီးလာချိန် FOV Guard က ဘာကြောင့် Descent မလုပ်တော့တာလဲ}}$
Bbox width သည် `0.15 * image_width` ရောက်လျှင် သို့မဟုတ်
`0.08 * image_width` ရောက်ပြီး `|ex|`,`|ey|` က half-image ရဲ့ 50% အတွင်း
ရှိလျှင် `capture_climb_latched_` latch ဖြစ်ပြီး
`fov_guard_descent_start_ratio` ရဲ့ descent bias/climb scaling ကို
မသုံးတော့ပါ။ Capture pocket သည် catcher body အောက်ပိုင်း
(`-1.00 <= rel_z <= -0.30`) ဖြစ်သဖြင့် drone သည် target ကို ကျော်တက်ရမည်ဖြစ်၍
centered ဖြစ်ချိန် PNG climb အမြန်ဆုံးကို ခွင့်ပြုပြီး အနည်းဆုံး
`terminal_climb_through_min_climb_mps = 1.0` ထားသည်။ Off-center ဖြစ်လာလျှင်
`center_full_ratio = 0.40` မှ `center_stop_ratio = 0.75` အတွင်း climb ကို
လျှော့သည်; width/height နှစ်ခုလုံး `saturation_ratio = 0.90` ကျော်
full-frame ဖြစ်လျှင် climb ကို ရပ်သည်။
