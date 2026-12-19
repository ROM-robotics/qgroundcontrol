# BYN Catch Mode — Implementation Guide

BYN Catch သည် QGroundControl ဘက်မှ စတင်ပေးသော custom catch workflow တစ်ခု ဖြစ်သည်။ အဓိက လုပ်ငန်းစဉ်မှာ-

1. BYN Catch confirm dialog ဖြင့် orbit search စတင်ခြင်း
2. Active Video View ပေါ်ရှိ YOLO green detection များကို ကြည့်ပြီး operator က target box တစ်ခုကို click ရွေးခြင်း
3. Click ထားသော exact frame ပေါ်မှ `LightTracker` ဖြင့် target ကို ခြေရာခံခြင်း
4. Vehicle ကို PX4 Offboard / guided velocity control သို့ safe handoff လုပ်ခြင်း
5. `byn_drone_follower` ရဲ့ PNG-only guidance ဖြင့် velocity + yaw-rate setpoint များကို stream လုပ်ပြီး drone ကို catch/track လုပ်ခြင်း
6. Target ပျောက်ခြင်း၊ cancel/manual stop သို့မဟုတ် failsafe timeout တွင် safe Hold/RTL transition လုပ်ခြင်း

> **မှတ်ချက်:** လက်ရှိ implementation တွင် RL/BC policy output ကို ရည်ရွယ်ချက်ရှိရှိ ပိတ်ထားပြီး (`USE_GG_28_BC_STEP_7_MLP_V4_PPO=0`) guidance သည် **PNG-only** ဖြစ်သည်။ BYN Catch သည် guided velocity control ကို support လုပ်သော firmware (ဥပမာ PX4 multirotor/VTOL) တွင်သာ enable ဖြစ်ပြီး APM ကဲ့သို့ unsupported firmware တွင် disabled ဖြစ်သည်။

---

## 1. End-to-End Flow (Color Mermaid)

```mermaid
flowchart TD
    classDef ui fill:#1565C0,stroke:#0D47A1,color:#FFFFFF,stroke-width:2px;
    classDef gate fill:#F9A825,stroke:#F57F17,color:#000000,stroke-width:2px;
    classDef orbit fill:#00838F,stroke:#005662,color:#FFFFFF,stroke-width:2px;
    classDef handoff fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef track fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef loss fill:#EF6C00,stroke:#E65100,color:#FFFFFF,stroke-width:2px;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;
    classDef done fill:#37474F,stroke:#263238,color:#FFFFFF,stroke-width:2px;

    A(["User: Flight Mode menu မှ BYN Catch ရွေး"]):::ui --> B{"canActivate<br/>active vehicle + flying<br/>guided velocity control supported?"}:::gate
    B -- No --> B0["BYN Catch disabled / start မဖြစ်"]:::stop
    B -- Yes --> C["Confirm Dialog<br/>radius=200 m, turns=1<br/>failsafe=10 min, speed=1 m/s"]:::ui
    C -- Cancel --> B0
    C -- Confirm --> D["Current position = orbit center<br/>Current altitude validate"]:::orbit
    D --> E["Vehicle::guidedModeOrbit<br/>MAV_CMD_DO_ORBIT ပို့"]:::orbit
    E -- command rejected --> HOLD["Safe Hold transition<br/>stream ရှိလျှင် zero stream ဆက်"]:::stop
    E -- accepted --> F["CATCH state = ORBIT_SEARCH<br/>failsafe timer စတင်"]:::orbit
    F --> G{"Vehicle coordinate update"}:::gate
    G --> G1{"Orbit radius အနီး<br/>ရောက်ပြီလား?"}:::gate
    G1 -- No --> G
    G1 -- Yes --> G2["Bearing delta စုဆောင်း<br/>turnsCompleted = degrees / 360"]:::orbit
    G2 --> G3{"Requested turns ပြည့်ပြီလား?"}:::gate
    G3 -- No --> G
    G3 -- Yes --> RTL["RTL path<br/>Smart RTL if supported<br/>stream ရှိလျှင် mode transition အထိ stream ဆက်"]:::done

    G --> CLICK{"Operator က green box ကို click?"}:::gate
    CLICK -- Yes --> H["Exact displayed frame sequence ကို select<br/>Box ကို ချက်ချင်း red ပြောင်း<br/>Orbit turn counting ရပ်"]:::handoff
    H --> I["CATCH_HANDOFF<br/>Current NED velocity + yaw_rate=0 ကို<br/>25 Hz ဖြင့် seed stream လုပ်<br/>200 ms warmup"]:::handoff
    I --> J["PX4 Offboard ကို MAV_CMD_DO_SET_MODE ဖြင့် request"]:::handoff
    J -- timeout / rejected --> HOLD
    J -- Offboard confirmed --> K["CATCH_TRACKING<br/>Follower output သို့ 0.4 s blend<br/>control 200 Hz + guidance 40 Hz + stream 25 Hz"]:::track
    K --> L{"Tracker observation fresh?"}:::gate
    L -- Yes --> M["VisionPngFollower: PNG + yaw control<br/>bbox_width/image_width >= 0.25 ဆိုလျှင်<br/>vz=0 ကို session အတွက် latch"]:::track
    M --> K
    L -- Lost / timeout --> N["COAST<br/>Coast velocity ကို timeout အထိ ထိန်း<br/>yaw_rate = 0"]:::loss
    N -- Fresh observation ပြန်ရ --> K
    N -- Coast timeout --> O["HOVER_LOST<br/>Stream (0,0,0,0) ကို ဆက်<br/>Offboard ထဲတွင်ပင် နေရစ်<br/>Orbit/search မပြန်"]:::loss

    F --> CANCEL{"Cancel / Manual Stop /<br/>Failsafe?"}:::gate
    H --> CANCEL
    I --> CANCEL
    K --> CANCEL
    M --> CANCEL
    N --> CANCEL
    O --> CANCEL
    CANCEL -- Cancel / manual stop --> HOLD
    CANCEL -- Failsafe timeout --> RTL
    HOLD --> DONE["Stream ရပ်ပြီး cleanup<br/>Detector/tracker/red overlay ရှင်း"]:::done
    RTL --> DONE
```

---

## 2. State Machine (Color Mermaid)

```mermaid
flowchart LR
    classDef idle fill:#78909C,stroke:#546E7A,color:#FFFFFF,stroke-width:2px;
    classDef orbit fill:#00838F,stroke:#005662,color:#FFFFFF,stroke-width:2px;
    classDef handoff fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef track fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef loss fill:#EF6C00,stroke:#E65100,color:#FFFFFF,stroke-width:2px;
    classDef stop fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;

    IDLE["IDLE"]:::idle -->|Confirm + orbit command OK| ORBIT["ORBIT_SEARCH"]:::orbit
    IDLE -->|Confirm + Position search| POSITION["POSITION_SEARCH"]:::orbit
    ORBIT -->|Green box click<br/>tracker init requested| HANDOFF["CATCH_HANDOFF"]:::handoff
    POSITION -->|Green box click<br/>tracker init requested| HANDOFF
    HANDOFF -->|Offboard confirmed| TRACK["CATCH_TRACKING"]:::track
    TRACK -->|Tracker lost / vision timeout| COAST["COAST"]:::loss
    COAST -->|Fresh valid observation| TRACK
    COAST -->|Coast timeout expired| HOVER["HOVER_LOST"]:::loss
    HANDOFF -->|Timeout / reject / init fail| STOP["STOP"]:::stop
    TRACK -->|Cancel / manual stop / failsafe| STOP
    COAST -->|Cancel / manual stop / failsafe| STOP
    HOVER -->|Cancel / manual stop / failsafe| STOP
    ORBIT -->|Turns complete / failsafe / cancel| STOP
    POSITION -->|Failsafe / cancel<br/>current mode unchanged| STOP
    STOP -->|Hold or RTL confirmed<br/>or vehicle က Offboard မှ ထွက်ပြီး confirm ဖြစ်| IDLE
    HOVER -.->|Remain HOVER_LOST<br/>fresh target ပြန်လာလျှင်လည်း<br/>automatic recovery မလုပ်| HOVER
```

### State တစ်ခုချင်း အဓိပ္ပါယ်

| State | အဓိပ္ပါယ် | ထွက်နိုင်သော လမ်းကြောင်း |
|---|---|---|
| `IDLE` | BYN Catch မလုပ်ဆောင်နေသော အခြေအနေ | Confirm + orbit command အောင်မြင်လျှင် `ORBIT_SEARCH` |
| `ORBIT_SEARCH` | Vehicle က orbit လှည့်နေပြီး local bearing/turn count ကို စောင့်ကြည့်နေသည်။ Video overlay တွင် green detection များ ပြသည် | Click → `CATCH_HANDOFF`; turns ပြည့်/failsafe/cancel → `STOP` |
| `POSITION_SEARCH` | Orbit command မပို့ဘဲ operator က current Position/Hold mode နဲ့ manual မောင်းနေစဉ် detection overlay ကို run ပေးသည်။ Turn count မလုပ်ပါ | Click → `CATCH_HANDOFF`; failsafe RTL / cancel → `STOP` (cancel လျှင် current flight mode ကို မပြောင်းပါ) |
| `CATCH_HANDOFF` | Click ရွေးထားသော target အတွက် velocity seed stream နှင့် Offboard mode handoff ကို လုပ်နေသည် | Offboard confirmed → `CATCH_TRACKING`; timeout/reject/tracker init fail → `STOP` |
| `CATCH_TRACKING` | Offboard တွင် tracker observation များကို follower ထံပေးပြီး PNG velocity + yaw-rate setpoint stream လုပ်နေသည် | Vision lost → `COAST`; cancel/manual/failsafe → `STOP` |
| `COAST` | Vision loss ဖြစ်ပြီး last coast velocity ကို timeout အထိ ထိန်းနေသည်။ Yaw rate ကို 0 ထားသည် | Fresh valid observation → `CATCH_TRACKING`; coast timeout → `HOVER_LOST`; cancel/failsafe → `STOP` |
| `HOVER_LOST` | Offboard ထဲတွင်ပင် ဆက်နေပြီး `(0,0,0,0)` setpoint ကို stream လုပ်သည်။ Orbit သို့ မပြန်၊ yaw search မဖွင့် | Cancel/manual/failsafe → `STOP` |
| `STOP` | Detector/tracker/red overlay ကို ရှင်းပြီး Hold သို့မဟုတ် RTL transition ကို စောင့်နေသည်။ Stream ရှိသေးလျှင် zero setpoint stream ကို ဆက်ပို့သည် | Hold/RTL confirmed သို့မဟုတ် Offboard မှ ထွက်ကြောင်းသေချာပြီးလျှင် stream ရပ်ကာ `IDLE` |

---

## 3. Handoff / Offboard Timing (Color Mermaid Sequence)

```mermaid
sequenceDiagram
    autonumber
    participant Op as Operator / Overlay
    participant S as BynCatchStatus
    participant C as BynCatchController
    participant W as BynDroneDetector Worker
    participant A as BynVehicleAdapter
    participant V as QGC Vehicle + FirmwarePlugin
    participant G as VisionPngFollower

    rect rgb(227, 242, 253)
    Note over Op,S: Green detection ပြထားချိန် Operator က box click
    Op->>S: beginTracking(frameSequence, x, y, width, height)
    S->>W: _startTrackingRequested(sequence, box)
    S-->>C: trackingChanged(true)
    C->>C: State = CATCH_HANDOFF<br/>turn counting ရပ်
    C->>A: BynVehicleAdapter(Vehicle) ဖန်တီး<br/>setCatchActive(true)
    C->>G: VisionPngFollower + config(actual frame dims, center principal)
    C->>G: begin_tracking()
    end

    rect rgb(255, 243, 224)
    Note over C,V: Warmup 200 ms — current NED velocity ကို yaw_rate=0 ဖြင့် 25 Hz stream
    loop 25 Hz stream
        C->>A: state()
        A-->>C: localPosition NED vx/vy/vz
        C->>V: sendGuidedVelocityYawRate(seed, 0, 0, 0)
    end
    end

    rect rgb(237, 231, 246)
    Note over W,C: Tracker exact frame မှ init ပြီး observation ပို့နိုင်သည်
    W->>W: LightTracker::init(clicked frame snapshot, box)
    W-->>S: trackingUpdated(sequence, normalized box, lost, stampNs)
    S-->>C: trackingObservation(...)<br/>latest observation mailbox သို့
    end

    rect rgb(232, 245, 233)
    Note over C,V: Offboard request နှင့် confirmation
    C->>V: enterGuidedVelocityControl()
    V->>V: PX4: MAV_CMD_DO_SET_MODE<br/>custom mode = OFFBOARD
    alt Offboard confirmed
        V-->>C: guidedVelocityControlActive() == true
        C->>C: State = CATCH_TRACKING<br/>_blendStartedAt = now
        C->>G: guidance timer စတင် 40 Hz
    else timeout 2 s / command rejected
        C->>C: STOP → Hold request<br/>zero stream ဆက် → Hold confirm ပြီးမှ stream ရပ်
    end
    end

    rect rgb(243, 229, 245)
    Note over C,G: Tracking — control 200 Hz, guidance 40 Hz, stream 25 Hz
    loop Control tick 200 Hz
        C->>C: mailbox မှ observation ယူ
        C->>G: on_detection(observation)
        C->>G: control_tick()
        G->>A: apply(VelocityYawRateSetpoint)
        A-->>A: latest setpoint သိမ်း
    end
    loop Guidance tick 40 Hz
        C->>G: guidance_tick()
        G->>A: publish_telemetry(...)
    end
    loop Stream tick 25 Hz
        C->>A: latestVelocitySetpoint()
        C->>V: sendGuidedVelocityYawRate(blended output)
        Note right of C: 0.4 s linear blend<br/>seed → follower/PNG output
    end
    end
```

---

## 4. Vision / Thread / Data Pipeline (Color Mermaid)

```mermaid
flowchart LR
    classDef source fill:#0277BD,stroke:#01579B,color:#FFFFFF,stroke-width:2px;
    classDef ui fill:#1565C0,stroke:#0D47A1,color:#FFFFFF,stroke-width:2px;
    classDef hub fill:#6A1B9A,stroke:#4A148C,color:#FFFFFF,stroke-width:2px;
    classDef worker fill:#00897B,stroke:#00695C,color:#FFFFFF,stroke-width:2px;
    classDef ctrl fill:#2E7D32,stroke:#1B5E20,color:#FFFFFF,stroke-width:2px;
    classDef guide fill:#F9A825,stroke:#F57F17,color:#000000,stroke-width:2px;
    classDef fw fill:#C62828,stroke:#8E0000,color:#FFFFFF,stroke-width:2px;

    SRC["Active Video View source<br/>UVC /dev/video9<br/>QtMultimedia<br/>Video Output stream"]:::source
    VO["VideoOutput<br/>contentRect + PreserveAspectFit/Crop"]:::source
    OV["BynDroneDetectionsOverlay.qml<br/>Green boxes + red tracked box<br/>click hit-test"]:::ui
    ST["BynCatchStatus<br/>QML singleton vision hub<br/>running / detections / sequence<br/>tracking / trackedBox / frame size"]:::hub
    DET["BynDroneDetector Worker thread"]:::worker
    YOLO["YOLO mujoco_drone.onnx<br/>green detections"]:::worker
    CACHE["Bounded recent frame cache<br/>keyed by frameSequence"]:::worker
    LT["LightTracker<br/>lighttrack_init/update.onnx<br/>red tracked box"]:::worker
    OBS["Observation bridge<br/>pixel/box → byn::DetectionObservation<br/>steady-clock stamp_sec/nanosec + received_at"]:::hub
    MB["Latest-observation mailbox<br/>mutex protected"]:::hub
    CTRL["BynCatchController<br/>State machine + timers<br/>control 200 Hz / guidance 40 Hz / stream 25 Hz"]:::ctrl
    G["VisionPngFollower<br/>PNG-only guidance<br/>coast / hover / altitude latch"]:::guide
    AD["BynVehicleAdapter<br/>FollowerState from Vehicle facts<br/>FRD→NED rotation + latest setpoint"]:::guide
    FW["FirmwarePlugin / PX4FirmwarePlugin<br/>supportsGuidedVelocityControl<br/>enter / send / leave"]:::fw
    V["QGC Vehicle / PX4"]:::fw

    SRC --> VO --> OV
    OV -->|running + active output| ST
    OV -->|click exact displayed box + frameSequence| ST
    ST -->|setVideoSink owner-aware| DET
    DET --> YOLO
    DET --> CACHE
    DET --> LT
    CACHE -->|exact clicked frame snapshot| LT
    YOLO -->|normalized green boxes| ST
    LT -->|normalized red box + lost + stampNs| ST
    ST --> OBS --> MB --> CTRL
    CTRL -->|on_detection + ticks| G
    G -->|VelocityYawRateSetpoint| AD
    CTRL -->|state / handoff / stop| AD
    AD -->|read positions / attitude / velocity| V
    CTRL -->|state / handoff / stop| FW
    FW --> V
```

### Thread နှင့် Timing အကျဉ်း

| အပိုင်း | Rate / Thread | တာဝန် |
|---|---|---|
| YOLO + LightTracker | Single worker `QThread` | Video frame ကို detector/tracker ဖြင့် process လုပ်ပြီး normalized box နှင့် `stampNs` ပို့သည် |
| UI / Overlay | Qt main thread | Green box ဆွဲခြင်း၊ click hit-test လုပ်ခြင်း၊ red tracked box ဆွဲခြင်း၊ active video sink ကို bind လုပ်ခြင်း |
| Observation mailbox | Mutex-protected latest slot | Worker/result မှ လာသော နောက်ဆုံး observation ကို controller tick များအတွက် သိမ်းသည် |
| Control timer | `200 Hz` (5 ms) | `VisionPngFollower::control_tick()` ကို ခေါ်ပြီး state transition စစ်ဆေးသည် |
| Guidance timer | `40 Hz` (25 ms) | `VisionPngFollower::guidance_tick()` ကို ခေါ်ပြီး PNG geometry/yaw update လုပ်သည် |
| Stream timer | `25 Hz` (40 ms) | `SET_POSITION_TARGET_LOCAL_NED` velocity + yaw-rate setpoint ကို vehicle သို့ stream လုပ်သည် |
| Failsafe timer | Dialog မှ သတ်မှတ်သည့် မိနစ် (default 10 min) | Timeout ဖြစ်ပါက RTL path ကို စတင်သည် |

---

## 5. Operator Experience နှင့် UI အသေးစိတ်

### 5.1 Activation နှင့် Dialog

`BynCatchController::canActivate()` သည် အောက်ပါအားလုံး မှန်ကန်မှသာ `true` ပြန်သည်-

- Active vehicle ရှိရမည်
- Vehicle flying ဖြစ်ရမည်
- Vehicle ရဲ့ firmware plugin က `supportsGuidedVelocityControl()` ကို support လုပ်ရမည် (PX4 multirotor/VTOL တွင် true; APM/generic တွင် default false)
- လက်ရှိ BYN Catch running မဖြစ်ရမည်

`BynCatchConfirmDialog.qml` တွင် ရှိပြီးသား default များကို ထိန်းသိမ်းထားပြီး **Position search (manual flight, no orbit)** checkbox ကို ထည့်ထားသည်။ Checkbox ကို check လုပ်ပါက Orbit Radius/Turns fields များ disable ဖြစ်ပြီး estimated orbit warning မပြဘဲ manual position search အကြောင်း note ကို ပြသည်။

| Field | Default | အပြုအမူ |
|---|---|---|
| Orbit Radius (m) | **200** | 0 ထက်ကြီးရမည် |
| Turns | **1** | 1 နှင့် အထက် whole number |
| Failsafe Timeout (min) | **10** | 1 နှင့် အထက် whole number |
| Orbit Speed | **1 m/s** | Fixed (UI မှ မပြောင်းနိုင်) |
| Warning Label | Estimated orbit time > failsafe timeout ဆိုလျှင် ပြ | `2π × radius × turns / speed` ဖြင့် ခန့်မှန်း |

**Confirm** နှိပ်မှသာ `BynCatchController::start()` ကို ခေါ်သည်။ **Cancel** နှိပ်ပါက dialog ပိတ်ပြီး ဘာမှမလုပ်ပါ။

### 5.2 Orbit Search (`ORBIT_SEARCH`)

- လက်ရှိ vehicle coordinate ကို orbit center အဖြစ် ယူသည်။
- `Vehicle::guidedModeOrbit(center, radius, amslAltitude, turns, velocityMps)` မှတဆင့် `MAV_CMD_DO_ORBIT` ကို ပို့သည်။
- PX4 v1.17 orbit task သည် `param4` turn count ကို အလိုအလျောက် မပြီးဆုံးစေသောကြောင့် QGC က coordinate update များမှ center ပတ်လည် bearing delta ကို စုဆောင်းပြီး `turnsCompleted = accumulatedDegrees / 360` ကို တွက်သည်။
- Vehicle သည် center မှ radius နီးလာသည်အထိ စောင့်ပြီးမှ turn စတင်ရေတွက်သည်။ ထို့ကြောင့် center မှ orbit radius သို့ ပြောင်းသွားသည့် အစပိုင်းကို turn အဖြစ် မရေတွက်မိပါ။
- Requested turns ပြည့်သွားပါက အရင် behavior အတိုင်း RTL path ကို သွားသည်။
- Operator က detection box ကို click လုပ်သည်နှင့် `_beginCatchHandoff()` စတင်ပြီး `_turnTracking = false` လုပ်ကာ turn ရေတွက်ခြင်းကို ဆိုင်းငံ့သည်။

### 5.2.1 Position Search (`POSITION_SEARCH`)

`Position search (manual flight, no orbit)` ကို check လုပ်ပြီး Confirm နှိပ်ပါက-

- `MAV_CMD_DO_ORBIT` ကို လုံးဝ မပို့ပါ။
- `_centerCoord` / orbit radius / turns တွက်ချက်မှုနှင့် turn counting ကို မလုပ်ပါ။
- Vehicle က လက်ရှိ flight mode (ဥပမာ Position/Hold) အတိုင်းပဲ ရှိနေပြီး operator က RC/QGC နဲ့ manual မောင်းနိုင်သည်။
- `BynCatchStatus.running` true ဖြစ်နေသဖြင့် detection overlay၊ green YOLO boxes နှင့် click-to-track handoff များ အတိုင်း အလုပ်လုပ်သည်။
- Dialog ရဲ့ failsafe timeout (default 10 min) က ဆက်အလုပ်လုပ်ပြီး timeout ဖြစ်ပါက RTL path ကို သွားသည်။
- Search phase မှာ cancel လုပ်ပါက vehicle ရဲ့ current flight mode ကို မပြောင်းဘဲ BYN Catch detection/failsafe ကိုပဲ ရပ်လိုက်သည်။ (Offboard catch ထဲ cancel လုပ်ပါက ယခင်အတိုင်း safe Hold transition လုပ်သည်။)
- Toolbar status label တွင် `BYN Catch (Position)` ဟု ပြသည်။

### 5.3 Detection Overlay နှင့် Click Selection

`BynCatchStatus.running` true ဖြစ်နေစဉ် active Video View output ပေါ်တွင် `BynDroneDetectionsOverlay.qml` ကို ပြသည်-

- YOLO model (`mujoco_drone.onnx`) မှ ထွက်လာသော detection များကို **green box** များအဖြစ် ဆွဲသည်။
- Video output geometry ကို `VideoOutput.contentRect` မှ ယူပြီး normalized box ကို-
  - `x = contentRect.x + box.x * contentRect.width`
  - `y = contentRect.y + box.y * contentRect.height`
  - `width = box.width * contentRect.width`
  - `height = box.height * contentRect.height`
  ဖြင့် map လုပ်သည်။ ထို့ကြောင့် `PreserveAspectFit` (letterbox ပါ) နှင့် `PreserveAspectCrop` (ဘေး crop ပါ) နှစ်မျိုးလုံးတွင် box များ မှန်ကန်စွာ နေရာချသည်။ Overlay ကို `clip: true` ထားသည်။
- Overlay သည် active video output ကိုသာ sink အဖြစ် bind လုပ်သည်။ Parent visibility ကို စစ်ဆေးပြီး hidden overlay တစ်ခုက အခြား active overlay ရဲ့ sink ကို မဖျက်နိုင်အောင် `BynCatchStatus::setVideoSink(videoSink, owner)` မှာ owner check ထည့်ထားသည်။
- Click လုပ်လျှင် overlay က click coordinate ကို contentRect ကနေ image coordinate သို့ ပြန်ပြောင်းပြီး ထိတဲ့ detection များထဲမှ အတိုဆုံး/အသေးဆုံး box ကို ရွေးသည်။
- ရွေးထားသော box ရဲ့ exact `frameSequence` နှင့် normalized box ကို `BynCatchStatus::beginTracking()` သို့ ပို့သည်။

`BynDroneDetector` worker သည် နောက်ဆုံး frame `12` ခုအထိ bounded recent-frame cache ကို `frameSequence` ဖြင့် သိမ်းထားသည်။ ထို့ကြောင့် click လုပ်ချိန် screen ပေါ်တွင် ပြထားသော frame သည် worker queue ထဲတွင် နောက်ကျသွားသော်လည်း **တိတိကျကျ ထို frame ပေါ်တွင်သာ** `LightTracker::init()` ကို လုပ်သည်။ Frame မတွေ့တော့ပါက wrong frame ပေါ်တွင် tracker မစတင်ဘဲ `trackingInitFailed` ပို့ပြီး catch ကို Hold သို့ abort လုပ်သည်။

Click လုပ်သည်နှင့်-

- `BynDroneDetector` သည် parent state တွင် tracking true လုပ်ပြီး `_trackedBox` ကို clicked box ဖြင့် ချက်ချင်း set လုပ်သည် → overlay တွင် box ကို **red** အဖြစ် ပြသည်။
- Green detections list ကို ရှင်းလင်းသည်။
- `LightTracker` init အောင်မြင်ပြီး ပထမ observation ပို့လာသောအခါ worker မှ normalized tracker box နှင့် `stampNs` ကို update လုပ်သည်။

### 5.4 Tracker Observation Contract

Worker thread မှ `BynDroneDetector` signal များကို main thread သို့ queued connection ဖြင့် ပို့သည်-

- `detectionsReady(sequence, detections)` — green YOLO boxes
- `trackingStarted(sequence)` — tracker init အောင်မြင်ကြောင်း
- `trackingUpdated(sequence, box, lost, stampNs)` — tracker box (normalized pixel fields ပါ) သို့မဟုတ် lost
- `trackingInitFailed(reason)` — tracker init မအောင်မြင်ခြင်း
- `frameDone(sequence)` — frame တစ်ခု process ပြီးဆုံးကြောင်း; `_inFlight` ကို အားလုံး completion path များတွင် ရှင်းရန်

`BynCatchStatus` သည် ဤ signal များကို QML singleton အနေဖြင့် စုစည်းပြီး controller သို့ `trackingObservation(sequence, box, lost, stampNs)` ဖြင့် ပို့သည်။ Controller က box ကို pixel coordinates ပြန်ပြောင်းပြီး `byn::DetectionObservation` အဖြစ် ဖန်တီးသည်-

```cpp
observation.received_at   = std::chrono::steady_clock::now();
observation.stamp_sec     = stampNs / 1'000'000'000LL;
observation.stamp_nanosec = stampNs % 1'000'000'000LL;
observation.x / y / width / height = pixel box
```

- `lost == true` သို့မဟုတ် box မရှိပါက `width = -1` ထားသည်။
- Worker stamp သည် `steady_clock` domain ဖြစ်ပြီး `VisionPngFollower::on_detection()` က လက်ခံသော `stamp_sec/nanosec` format အတိုင်း ဖြစ်သည်။
- Observation ကို mutex-protected **latest-observation mailbox** တွင် သိမ်းထားပြီး control/guidance tick များက နောက်ဆုံး observation ကို ယူသုံးသည်။

---

## 6. CATCH_HANDOFF နှင့် Offboard Transition အသေးစိတ်

### 6.1 Follower Object ဖန်တီးခြင်းနှင့် Camera Config Override

Click ဖြစ်ပြီး `CATCH_HANDOFF` စတင်ချိန်တွင် `BynCatchController::_beginCatchHandoff()` သည်-

1. `BynVehicleAdapter` ကို လက်ရှိ `Vehicle*` ဖြင့် ဖန်တီးသည်။
2. `VisionPngConfig` ကို ဖန်တီးသည်။ Default များသည် `vision_png_params.yaml` နှင့် ကိုက်ညီသည်-
   - `stop_width_ratio = 0.25`
   - `coast_thresh_timeout_seconds = 0.10`
   - `detection_timeout_seconds = 0.20`
   - `lost_thresh_timeout_seconds = 1.0`
   - `mpc_yawrate_auto_max = 60°`, `horizontal_speed = 6 m/s`, etc.
3. **Actual frame dimensions** ကို `BynCatchStatus.frameWidth/frameHeight` မှ ယူပြီး config ကို override လုပ်သည်-
   - `image_width`, `image_height` = actual frame size
   - `principal_point_x = image_width / 2`
   - `principal_point_y = image_height / 2`
   - `focal_length = image_height / 2` (upward video ၏ 90° vertical FOV အတွက်; 640×480 ဆိုလျှင် focal ≈ 240 px)
4. `camera_to_body` ကို upward camera geometry အတိုင်း သတ်မှတ်သည်။
5. `VisionPngFollower` ကို `std::move(adapter)` ဖြင့် ဖန်တီးပြီး `begin_tracking()` ကို ခေါ်သည်။ ထို function က PNG/tracker state များကို session အသစ်အတွက် reset လုပ်ပြီး `state_ = MissionStage::INTERCEPT` ထားသည်။

### 6.2 Seed Velocity Stream နှင့် Warmup

`CATCH_HANDOFF` တွင် `BynVehicleAdapter::state()` ကို ဖတ်ပြီး QGC `Vehicle` ၏ `localPosition` facts (NED) မှ `vx/vy/vz` ကို ရယူသည်-

- `horizontal_velocity_valid == true` ဖြစ်လျှင် `vx`, `vy` ကို ယူသည်၊ မဟုတ်ပါက 0 ထားသည်။
- `vertical_velocity_valid == true` ဖြစ်လျှင် `vz` ကို ယူသည်၊ မဟုတ်ပါက 0 ထားသည်။
- `yaw_rate = 0` ထားသည်။
- Stream timer သည် **25 Hz (40 ms)** ဖြင့် setpoint များကို ပို့သည်။
- `_handoffStartedAt` မှ **200 ms** warmup ပြီးမှ Offboard ကို request လုပ်သည်။
- Warmup နှင့် Offboard confirmation စောင့်နေစဉ်အတွင်း seed velocity ကို current vehicle velocity မှ ဆက်လက် update လုပ်သည်။

ဤအဆင့်သည် PX4 Offboard သို့ မဝင်မီ setpoint stream ကို အရင်စတင်ထားရန် လိုအပ်ချက်နှင့် ကိုက်ညီပြီး mode ပြောင်းချိန်တွင် velocity ခုန်မသွားအောင် ကူညီသည်။

### 6.3 Offboard Request / Confirm / Reject

Warmup ပြီးလျှင် controller က `enterGuidedVelocityControl()` ကို ခေါ်သည်။ PX4 plugin က-

- `MAV_CMD_DO_SET_MODE` ကို `MAV_MODE_FLAG_CUSTOM_MODE_ENABLED` နှင့် custom mode `PX4CustomMode::OFFBOARD` ဖြင့် ပို့သည်။
- Controller က `guidedVelocityControlActive()` (PX4 custom mode ၏ main mode == `OFFBOARD`) ကို 5 ms control tick တွင် စစ်ဆေးသည်။
- Confirm ဖြစ်ပါက `_offboardConfirmed = true`, `_blendStartedAt = now` ထားပြီး state ကို `CATCH_TRACKING` ပြောင်းကာ guidance timer (40 Hz) ကို စတင်သည်။
- `2 s` timeout အတွင်း confirm မဖြစ်ပါက Hold သို့ abort လုပ်သည်။
- `MAV_CMD_DO_SET_MODE` command result reject ဖြစ်ပါက `mavCommandResult` handler မှတဆင့် Hold သို့ abort လုပ်သည်။
- Track handoff အတွင်း `trackingInitFailed` ဖြစ်ပါက Hold သို့ abort လုပ်သည်။

### 6.4 Ramp / Blend

Offboard confirm ပြီးနောက် `CATCH_TRACKING` တွင် stream output ကို 0.4 s linear blend ဖြင့် seed velocity မှ follower/PNG output သို့ ပြောင်းသည်-

```text
out.vx = (1 - blend) * seed.vx + blend * target.vx
out.vy = (1 - blend) * seed.vy + blend * target.vy
out.vz = (1 - blend) * seed.vz + blend * target.vz
out.yaw_rate = blend * target.yaw_rate
blend = clamp(elapsed / 0.4 s, 0, 1)
```

Target setpoint မရှိသေးပါက zero ကို အသုံးပြုသည်။ Follower ၏ control tick သည် ပထမ tick ကတည်းက setpoint ကို `BynVehicleAdapter` ထံ ပေးပို့လေ့ရှိသည်။

---

## 7. Vision Guidance — Upward Camera Geometry နှင့် PNG Control

### 7.1 Camera Coordinate Frames

MuJoCo XML ရှိ upward camera သည်-

```xml
<camera name="upward" mode="fixed" pos="0.85 0 0.435" quat="0 1 0 0" fovy="90"/>
```

ထို camera အတွက် coordinate relationship များမှာ-

- `+X_cam = +X_body`
- `+Y_cam = -Y_body`
- `+Z_cam = -Z_body`
- CV optical axis `+Z_cv = -Z_cam = +Z_body` ဖြစ်သဖြင့် body ရဲ့ အပေါ်သို့ ကြည့်သည်။

CV camera frame (x right, y down, z optical forward) မှ PX4 FRD body frame (x forward, y right, z down) သို့ rotation သည်-

```text
R_c2b = [[1,  0,  0],
         [0, -1,  0],
         [0,  0, -1]]
```

ဖြစ်သည်။ `VisionPngConfig`/`CameraConfig` သည် CV convention ကို သိမ်းပြီး `camera_to_body` matrix အဖြစ် သိမ်းသည်။ Config ဖတ်ရာတွင် proper rotation matrix ဟုတ်မဟုတ် (`R^T R = I`, determinant = 1) ကို validate လုပ်သည်။ Optical center `(0.85, 0, 0.435)` FLU ကို body frame FRD တွင် `position_body_m = [0.85, 0, -0.435]` အဖြစ် မှတ်ထားသည်။

### 7.2 Body → NED Rotation (BynVehicleAdapter)

`BynVehicleAdapter::state()` သည် QGC `VehicleFactGroup` မှ-

- `roll` (degrees) → radians
- `pitch` (degrees) → radians
- `heading` (degrees, 0..360) → radians, `[-π, π]` သို့ wrap

ပြောင်းပြီး standard FRD body → NED rotation ကို-

```text
R_body_to_ned = Rz(yaw) * Ry(pitch) * Rx(roll)
```

ဖြင့် တွက်သည်။ ထို့ကြောင့် CV pixel ray `[ex, ey, focal]` သည်-

```text
ray_body_frd = R_c2b * [ex, ey, focal]
ray_ned      = R_body_to_ned * ray_body_frd
```

ဖြင့် NED frame သို့ ရောက်ပြီး elevation `LOS_angle_v` နှင့် azimuth `LOS_angle_z` ကို တွက်သည်။ ဥပမာ target သည် image center ရဲ့ အပေါ်ဘက်တွင်ရှိပါက upward camera တွင် body-up ray ဖြစ်သဖြင့် NED `vz < 0` (climb) command ထွက်သည်။ Target သည် image ရဲ့ ညာဘက်တွင်ရှိပါက CV x → body forward ဖြစ်သဖြင့် yaw 0 တွင် NED `vx > 0` ထွက်သည်။

### 7.3 PNG-Only Guidance

- `rom_define_byn_follower.h` တွင် RL macro များကို 0 ထားသည်။
- `VisionPngFollower` သည် detection အသစ်တိုင်းအတွက် pixel error `ex`, `ey` ကို center မှ တွက်ပြီး LOS angles များကို update လုပ်သည်။
- Horizontal velocity ကို PNG angle များမှ တွက်သည်။ Vertical velocity ကို PNG + PID complementary blend ဖြင့် တွက်ပြီး configured NED limits အတွင်း clamp လုပ်သည်။
- Yaw rate ကို PID ဖြင့် တွက်ပြီး `mpc_yawrate_auto_max` (default 60°/s) အတွင်း clamp လုပ်သည်။
- Tracker observation များသည် timestamp stale/future/out-of-order ဖြစ်ပါက follower က reject လုပ်သည်။
- `coast_thresh_timeout_seconds = 0.10`, `detection_timeout_seconds = 0.20`, `lost_thresh_timeout_seconds = 1.0` များဖြင့် vision loss logic ကို စီမံသည်။

### 7.4 Altitude Hold Latch (`bbox_width / image_width >= 0.25`)

Follower သည် tracked bbox width ကို actual `config_.image_width` နှင့် နှိုင်းယှဉ်သည်-

```text
detect_w >= stop_width_ratio * image_width
detect_w >= 0.25 * image_width
```

ပြည့်မီသည်နှင့် `altitude_hold_latched_` ကို `true` လုပ်ပြီး **catch session တစ်ခုလုံးအတွက်** `vz = 0` ကို latch လုပ်သည်။ နောက်ပိုင်း bbox ပြန်သေးသွားလည်း latch မပြန်ဖြစ်ပါ။ ထို latch သည် vertical velocity `final_vz_cmd`, `last_vz_png_only_`, `last_vz_pid_correction_`, `coast_vz_cmd_` များကို 0 လုပ်သော်လည်း horizontal PNG velocity နှင့် yaw-rate control ကို ဆက်လက်အလုပ်လုပ်စေသည်။ `begin_tracking()` အသစ်တွင် latch ကို reset လုပ်သည်။

---

## 8. Vision Loss — COAST နှင့် HOVER_LOST

Controller ၏ vision loss management သည် အောက်ပါအတိုင်း အလုပ်လုပ်သည်-

1. Tracker က target မတွေ့တော့ကြောင်း `lost` signal ပို့ခြင်း သို့မဟုတ် valid observation မလာတာ `detection_timeout_seconds` (0.20 s) ကျော်လွန်ခြင်းဖြင့် loss ကို သိသည်။
2. `CATCH_TRACKING` မှ `COAST` သို့ ပြောင်းသည်။ `_coastReferenceAt` ကို နောက်ဆုံး valid observation အချိန်အဖြစ် သတ်မှတ်သည်။
3. `COAST` တွင် follower က last coast translation velocity ကို ထိန်းပေးပြီး controller က stream ကို ဆက်ပို့သည်။ `yaw_rate = 0` ဖြစ်ပြီး yaw search/re-search မလုပ်ပါ။
4. Target ပြန်တွေ့ပြီး fresh valid observation ရလာပါက `COAST → CATCH_TRACKING` ပြန်သွားသည်။
5. `coast_thresh_timeout_seconds` (0.10 s) ကုန်ဆုံးပါက `COAST → HOVER_LOST` ပြောင်းသည်။
6. `HOVER_LOST` တွင်-
   - Offboard mode ထဲတွင်ပင် ဆက်နေသည်။
   - `SET_POSITION_TARGET_LOCAL_NED` ကို `(vx, vy, vz, yaw_rate) = (0, 0, 0, 0)` ဖြင့် 25 Hz stream ဆက်လုပ်သည်။
   - Orbit သို့ မပြန်ပါ။ Yaw search မဖွင့်ပါ။
   - Fresh target observation ပြန်လာသော်လည်း automatic recovery မလုပ်ဘဲ `HOVER_LOST` တွင် ဆက်နေသည်။ ထွက်လိုပါက cancel/manual stop သို့မဟုတ် failsafe RTL ဖြင့်သာ ထွက်သည်။

Follower core `VisionPngFollower` တွင်လည်း detection timeout ဖြစ်ပါက zero velocity/yaw publish လုပ်ခြင်း၊ coast translation ကို yaw 0 ဖြင့် ထိန်းခြင်း၊ `TRACK_LOST` တွင် zero velocity/yaw ထိန်းခြင်းနှင့် yaw search မလုပ်ခြင်းတို့ကို သီးခြားအကောင်အထည်ဖော်ထားသည်။ Controller က session-level state machine နှင့် Offboard stream ကို ထိန်းချုပ်သည်။

---

## 9. Cancel / Manual Stop / Failsafe RTL — Safe Mode Transitions

### 9.1 Cancel သို့မဟုတ် Manual Stop

`BynCatchController::cancel()` ခေါ်ခြင်း သို့မဟုတ် catch အတွင်း manual flight-mode ပြောင်းခြင်းတွင် `_beginStopTransition(false, reason)` ကို သုံးသည်-

1. `_state = STOP`, `_turnTracking = false`, `_guidanceTimer.stop()`, `_failsafeTimer.stop()` လုပ်သည်။
2. `BynCatchStatus::setRunning(false)` ခေါ်ပြီး detector/tracker ကို ရပ်ကာ green/red overlay ကို ရှင်းလင်းသည်။
3. Adapter ၏ `setCatchActive(false)` ကို ခေါ်ပြီး re-enter Offboard request များ မဖြစ်စေရန် တားသည်။
4. လက်ရှိ stream active ဖြစ်ပြီး vehicle က Offboard/guided velocity active ဖြစ်နေပါက-
   - Stream timer ကို ဆက်လက်အလုပ်လုပ်စေပြီး `STOP` state အတွက် zero setpoint `(0,0,0,0)` ကို 25 Hz ဆက်ပို့သည်။
   - Firmware plugin ရဲ့ `leaveGuidedVelocityControl()` ကို ခေါ်သည်။ PX4 plugin က `MAV_CMD_DO_SET_MODE` ဖြင့် Hold (`AUTO_LOITER`) ကို request လုပ်သည်။
   - Control tick တွင် Hold confirmed (`flightMode == pauseFlightMode()`) ဖြစ်ကြောင်း သို့မဟုတ် vehicle က Offboard မှ ထွက်ပြီး non-Offboard mode ဖြစ်ကြောင်း စစ်ဆေးသည်။ Confirm ဖြစ်မှသာ stream timer ကို ရပ်ပြီး cleanup လုပ်သည်။
   - မဖြစ်သေးပါက 500 ms တိုင်း Hold request ကို ပြန်ပို့သည်။ **Vehicle က Offboard ထဲတွင် ရှိနေသရွေ့ stream ကို ဘယ်တော့မှ ရပ်မပစ်ပါ။**
5. Stream active မဟုတ်သူ (ဥပမာ `ORBIT_SEARCH`) ဖြစ်ပါက Hold request ကို ပို့ပြီး cleanup လုပ်သည်။ `POSITION_SEARCH` ဖြစ်ပါက current flight mode ကို မပြောင်းဘဲ cleanup လုပ်သည်။

Manual flight-mode change ကိုလည်း `flightModeChanged` signal မှ ဖမ်းသည်-

- `ORBIT_SEARCH` အတွင်း Hold ကို manual ရွေးပါက manual stop အဖြစ် သတ်မှတ်သည်။ (Orbit command ကိုယ်တိုင် mode ပြောင်းသည့် event များကို မမှားယွင်းစေရန် အခြား mode များကို ignore လုပ်သည်။)
- Catch state များအတွင်း vehicle က Offboard မှ ထွက်ပြီး Hold ဖြစ်သွားပါက stream ရပ်ပြီး cleanup လုပ်သည်။ အခြား non-Offboard mode ဖြစ်ပါက safe stop transition ကို စတင်သည်။

### 9.2 Failsafe Timeout နှင့် RTL

Dialog တွင် သတ်မှတ်ထားသော failsafe timeout (default **10 min**) ကုန်ဆုံးပါက `_finishAndRtl(reason)` ကို ခေါ်သည်-

- `_rtlSent = true` လုပ်ပြီး `_beginStopTransition(true, reason)` သို့ သွားသည်။
- `ORBIT_SEARCH` ကဲ့သို့ streaming မရှိသေးသော အခြေအနေတွင် RTL mode ကို request (Smart RTL support ရှိလျှင် Smart RTL, မဟုတ်ပါက RTL) လုပ်ပြီး cleanup လုပ်သည်။
- Active catch (streaming) ဖြစ်နေပါက-
  - Detector/tracker/overlay ကို ရှင်းပြီး state ကို `STOP` ထားသည်။
  - Stream ကို ဆက်ထားပြီး zero setpoint `(0,0,0,0)` ပို့သည်။
  - `flightMode` property ကို RTL/Smart RTL mode သို့ non-blocking set လုပ်သည်။
  - Control tick တွင် RTL mode confirm ဖြစ်ခြင်း သို့မဟုတ် vehicle က Offboard မှ ထွက်ပြီး non-Offboard ဖြစ်ကြောင်း စစ်ဆေးသည်။ Confirm ဖြစ်မှသာ stream ရပ်ပြီး cleanup လုပ်သည်။
  - 500 ms တိုင်း RTL request ကို ပြန်ပို့သည်။ Offboard ထဲတွင် ရှိနေသရွေ့ stream ကို မရပ်ပါ။

### 9.3 အခြား Abort အခြေအနေများ

| အခြေအနေ | လုပ်ဆောင်ချက် |
|---|---|
| Orbit command rejected (`mavCommandResult` != accepted) | Hold transition နှင့် cleanup |
| Offboard request rejected / 2 s timeout | Hold transition; stream ရှိလျှင် zero stream ဆက်ပြီး Hold/Offboard exit confirm ပြီးမှ ရပ် |
| Tracker init failed (models မရှိ / frame မတွေ့ / init exception) | Hold transition; overlay ရှင်း; stream ရှိလျှင် safe stream ဆက် |
| Vehicle flying false ဖြစ်ခြင်း | Cancel/Hold transition |
| Active vehicle change | Old vehicle သို့ zero setpoint + `leaveGuidedVelocityControl()` ပို့ပြီး cleanup |
| Tracker models unavailable | Detector worker က `trackingInitFailed` ပို့; controller က Hold transition |

---

## 10. Firmware Abstraction (PX4 / APM)

`FirmwarePlugin` တွင် guided velocity control အတွက် virtual method များကို ထည့်ထားပြီး controller ထဲတွင် `if (px4)` branch များ မရှိပါ။

| Virtual / Wrapper | Default (`FirmwarePlugin`) | PX4 Implementation |
|---|---|---|
| `supportsGuidedVelocityControl(const Vehicle*)` / `Vehicle::supportsGuidedVelocityControl()` | false | `vehicle->multiRotor() \|\| vehicle->vtol()` တွင် true |
| `enterGuidedVelocityControl(Vehicle*)` | no-op | `MAV_CMD_DO_SET_MODE` ဖြင့် `PX4CustomMode::OFFBOARD` request |
| `isGuidedVelocityControlActive(const Vehicle*)` / `Vehicle::guidedVelocityControlActive()` | false | `px4_custom_mode.main_mode == PX4_CUSTOM_MAIN_MODE_OFFBOARD` စစ်ဆေးသည် |
| `sendGuidedVelocityYawRate(Vehicle*, vx, vy, vz, yawRate)` | no-op | `SET_POSITION_TARGET_LOCAL_NED` ကို `MAV_FRAME_LOCAL_NED`, velocity-only type mask, `yaw_rate` ဖြင့် encode လုပ်ပြီး primary link မှ ပို့သည် |
| `leaveGuidedVelocityControl(Vehicle*)` | no-op | `MAV_CMD_DO_SET_MODE` ဖြင့် `PX4CustomMode::AUTO_LOITER` (Hold) request |

- `Vehicle` တွင် `Q_INVOKABLE` wrapper များ ထည့်ထားသည်။
- `VehicleSupports` တွင် `guidedVelocityControl` property ထည့်ထားသည်။
- APM plugin သည် base default အတိုင်း unsupported ဖြစ်နေသဖြင့် `canActivate()` false ဖြစ်ပြီး BYN Catch UI disabled ဖြစ်သည်။

### `SET_POSITION_TARGET_LOCAL_NED` Encoding

PX4 plugin က velocity + yaw-rate control အတွက် `type_mask` တွင်-

- position x/y/z ignore
- acceleration ax/ay/az ignore
- force-set bit
- yaw ignore

များကို set လုပ်ပြီး velocity `vx/vy/vz` နှင့် `yaw_rate` ကိုသာ အသုံးပြုသည်။ `yaw` field ကို 0 ထားပြီး `yaw_rate` ဖြင့် ထိန်းသည်။ Setpoint များကို `BynVehicleAdapter::sendGuidedVelocityYawRate()` မှတဆင့် `Vehicle::sendGuidedVelocityYawRate()` → `FirmwarePlugin::sendGuidedVelocityYawRate()` လမ်းကြောင်းအတိုင်း ပို့သည်။

---

## 11. BynVehicleAdapter အသေးစိတ်

`BynVehicleAdapter final : public byn::Follower` သည် QGC `Vehicle` နှင့် follower contract ကို ချိတ်ဆက်ပေးသည်-

| Method | အလုပ်လုပ်ပုံ |
|---|---|
| `state()` | `VehicleFactGroup` မှ roll/pitch/heading (degrees) ကို radians ပြောင်းပြီး `body_to_ned = Rz(y) Ry(p) Rx(r)` တွက်သည်။ `localPosition` facts မှ `z`, `vx`, `vy`, `vz` နှင့် valid flags များယူသည်။ `armed`, `external_control_active = guidedVelocityControlActive()`, `return_home_valid/active` များကို ဖြည့်သည်။ |
| `capabilities()` | `position_hold`/`hover` = vehicle ရှိလျှင် true; `velocity_yaw_rate = vehicle->supportsGuidedVelocityControl()` |
| `prepare()` | vehicle ရှိပြီး guided velocity control support ရှိလျှင် true |
| `can_return_home()` | `state().return_home_valid` |
| `apply(VelocityYawRateSetpoint)` | Latest setpoint ကို mutex-protected storage တွင် သိမ်းသည် |
| `apply(FlightRequest::Arm)` | Vehicle disarmed ဖြစ်နေလျှင် 1 s cooldown ဖြင့် arm request လုပ်သည် (tick တိုင်းမပို့) |
| `apply(FlightRequest::EnableExternalControl)` | Catch active ဖြစ်ပြီး active မဖြစ်သေးလျှင် 500 ms cooldown ဖြင့် `enterGuidedVelocityControl()` ခေါ်သည် |
| `apply(FlightRequest::VelocityHeartbeat / PositionHeartbeat)` | Stream timer က ထိန်းသောကြောင့် no-op |
| `apply(FlightRequest::ReturnHome)` | Return home active မဟုတ်ပါက 1 s cooldown ဖြင့် RTL request |
| `publish_telemetry()` / `record()` | Telemetry/CSV side effect မရှိဘဲ no-op/empty result ပြန်သည် |
| `latestVelocitySetpoint()` / `hasVelocitySetpoint()` | Stream timer အတွက် latest command ကို ဖတ်သည် |

Adapter သည် `state()` ကို main thread မှ ဖတ်ပြီး setpoint storage ကို mutex ဖြင့် ကာကွယ်ထားသည်။ `FRD → NED` conversion ကို attitude မှ မှန်ကန်စွာ တွက်ထားသဖြင့် upward camera PNG output သည် body frame နှင့် ကိုက်ညီသည်။

---

## 12. Config / Files / Build Integration

### 12.1 Follower Config

`myanmar_developer/byn_drone_follower/config/`

- `vision_png_params.yaml`
  - `focal_length: 240.0`
  - `image_width: 640`, `image_height: 480`
  - `mpc_yawrate_auto_max: 60.0`
  - `coast_thresh_timeout_seconds: 0.10`
  - `lost_thresh_timeout_seconds: 1.0`
  - `detection_timeout_seconds: 0.20`
  - `approach_enabled: false`
  - `stop_width_ratio: 0.25`
- `camera_params.yaml`
  - `byn_catch` section တွင် `principal_point: [320.0, 240.0]`
  - `camera_frame: cv`, `body_frame: px4_frd`
  - `camera_to_body: [[1,0,0],[0,-1,0],[0,0,-1]]`
  - `position_body_m: [0.85, 0.0, -0.435]`

Follower library သည် external Eigen3/yaml-cpp header များကို မလိုတော့ဘဲ internal small math subset (`include/byn/math3.hpp`) နှင့် minimal YAML reader (`src/runtime.cpp`) ကို အသုံးပြုသည်။ Logger ရဲ့ `emit()` method ကို Qt `emit` macro နှင့် conflict မဖြစ်အောင် `write()` သို့ ပြောင်းထားသည်။

### 12.2 CMake နှင့် Runtime Assets

`src/Toolbar/CMakeLists.txt` က-

- `byn_drone_detector` နှင့် `byn_drone_follower` library နှစ်ခုကို build/link လုပ်သည်။
- `ToolbarModule` အတွက် `BynCatchController`, `BynCatchStatus`, `BynDroneDetector`, `BynVehicleAdapter` sources များကို ထည့်သည်။
- Build tree ထဲသို့ အောက်ပါ runtime assets များကို copy လုပ်သည်-
  - `byn_drone_detector/lib/libonnxruntime.so.1.18.1`
  - `byn_drone_detector/lib/librom_tools.so.0`
  - `byn_drone_detector/model/yolov5/mujoco_drone.onnx`
  - `byn_drone_detector/model/light_track/lighttrack_init.onnx`
  - `byn_drone_detector/model/light_track/lighttrack_update.onnx`
- Package install (AppImage / `.deb`) တွင် `mujoco_drone.onnx` နှင့် LightTracker model များကို `${CMAKE_INSTALL_DATADIR}/byn_drone_detector/model/` အောက်သို့ ထည့်သွင်းသည်။ AppImage ထဲတွင် `appDir/../share/byn_drone_detector/model/...` ကို detector က ရှာဖွေသည်။
- `BYN_DRONE_DETECTOR_DEFAULT_MODEL_PATH` နှင့် `BYN_DRONE_DETECTOR_DEFAULT_LIGHTTRACK_DIR` compile definition များ သတ်မှတ်သည်။ `BYN_DRONE_DETECTOR_MODEL_PATH` environment variable ဖြင့်လည်း model အစားထိုးနိုင်သည်။
- Main executable အတွက် `$ORIGIN/../byn_drone_detector/lib` RPATH ထည့်ထားသည်။

### 12.3 အဓိက Source Files

| File | တာဝန် |
|---|---|
| `myanmar_developer/byn_catch/BynCatchController.{h,cc}` | Orbit search၊ handoff၊ tracking/coast/hover၊ Hold/RTL state machine နှင့် timers |
| `myanmar_developer/byn_catch/BynCatchStatus.{h,cc}` | QML singleton vision/running/tracker state hub |
| `myanmar_developer/byn_catch/BynDroneDetector.{h,cc}` | Worker thread YOLO detector + LightTracker + frame cache/observation signals |
| `myanmar_developer/byn_catch/BynVehicleAdapter.{h,cc}` | `byn::Follower` adapter နှင့် QGC `Vehicle` state/firmware setpoint bridge |
| `src/Toolbar/BynDroneDetectionsOverlay.qml` | Green/red box drawing၊ contentRect mapping၊ click hit-test၊ active sink binding |
| `src/Toolbar/BynCatchConfirmDialog.qml` | Default dialog fields၊ validation၊ warning label |
| `src/FirmwarePlugin/FirmwarePlugin.{h,cc}` | Guided velocity control virtuals |
| `src/FirmwarePlugin/PX4/PX4FirmwarePlugin.{h,cc}` | PX4 Offboard/Hold mode နှင့် `SET_POSITION_TARGET_LOCAL_NED` encoding |
| `src/Vehicle/Vehicle.{h,cc}` / `VehicleSupports.{h,cc}` | Q_INVOKABLE wrappers နှင့် capability property |
| `myanmar_developer/byn_drone_follower/include/byn/vision_png_follower.hpp` / `src/vision_png_follower.cpp` | PNG guidance၊ coast/hover၊ altitude latch |
| `myanmar_developer/byn_drone_follower/include/byn/math3.hpp` / `src/runtime.cpp` | Embedded math subset နှင့် YAML/config loader |

---

## 13. အနှစ်ချုပ်

- BYN Catch သည် **orbit search → operator click → exact-frame tracker → guided Offboard handoff → PNG tracking → safe stop/RTL** လမ်းကြောင်းအတိုင်း အလုပ်လုပ်သည်။
- Operator က green box ကို click လုပ်သည်နှင့် box သည် red ဖြစ်သွားပြီး ထို exact frame/box ပေါ်တွင်သာ tracker စတင်သည်။
- Offboard သို့ မဝင်မီ current NED velocity ကို `yaw_rate = 0` ဖြင့် 25 Hz stream လုပ်ပြီး 200 ms warmup ပြီးမှ Offboard request၊ confirm ပြီးမှ 0.4 s blend ဖြင့် follower output ကို လွှဲသည်။
- Follower သည် upward camera geometry ကို MuJoCo `quat="0 1 0 0"` မှ မှန်ကန်စွာ ရယူပြီး PNG-only guidance ကို run သည်။ `bbox_width / image_width >= 0.25` ဖြစ်လျှင် `vz = 0` ကို session အတွက် latch လုပ်သည်။
- Vision loss တွင် coast timeout အထိ last coast velocity ကိုထိန်းပြီး ပြီးလျှင် `(0,0,0,0)` ဖြင့် `HOVER_LOST` တွင် Offboard ထဲ၌ပင် ဆက်နေသည်။ Orbit/yaw search မပြန်ပါ။
- Cancel/manual stop နှင့် failsafe RTL များတွင် Offboard ထဲ၌ stream ကို ရုတ်တရက် မရပ်ဘဲ zero setpoint stream ဆက်ပေးကာ Hold/RTL confirm ပြီးမှသာ stream ရပ်သည်။
- Firmware ကွဲပြားမှုများကို `FirmwarePlugin` virtuals များဖြင့် ခွဲထုတ်ထားပြီး APM ကဲ့သို့ guided velocity control မပံ့ပိုးသော firmware များတွင် BYN Catch ကို disable လုပ်ထားသည်။
