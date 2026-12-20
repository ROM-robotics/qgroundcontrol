# $\color{#00c853}{\text{Camera Parameter Calculation လမ်းညွှန်}}$

> **Simulation-only update (2026-12-20):** လက်ရှိ MuJoCo XML camera ကို
> `pos="0 0 0.435"` (centered x/y=0) သို့ ပြောင်းထားသည်။ Q2 နှင့်
> comparison table များတွင် current centered value ကို ဖော်ပြထားပြီး
> Q1/Q3/Q4 ထဲက `0.85 m` forward offset သည် မူလ/hardware design reference
> (real build အတွက် Q3 range-based correction နှင့် ပြန်သုံးရန်) ဖြစ်သည်။

## $\color{red}{\text{Q1 — PNG တွင် တွက်ထားသော Camera Parameters များကား အဘယ်နည်း။ MuJoCo Simulator Models မှ Camera Parameters နှင့် တူရဲ့လား။}}$

**Q:** PNG မှာ တွက်ထားတဲ့ camera parameters တွေကို ဖော်ပြပါ။ အဲ့ဒါတွေက
`/home/mr_robot/Desktop/Git/catchy_aerial_interception/src/mujoco_4-1-2_px4_1-17_sim/models`
မှာ သုံးထားတဲ့ camera parameters နဲ့ တူရဲ့လား စစ်ဆေးပါ။

**A:**

### $\color{cyan}{\text{1. PNG က Camera Parameters ကို ဘယ်လို သတ်မှတ်သလဲ}}$

QGC BYN Catch ၏ PNG follower config ကို
`myanmar_developer/byn_catch/BynCatchController.cc` ထဲက
`buildVisionPngConfig()` က ဖန်တီးသည်။ QGC သည် camera YAML ဖိုင်ကို
runtime တွင် မဖတ်ဘဲ code ထဲက default ကို သတ်မှတ်ပြီး လက်ရှိ video frame ၏
အမှန်တကယ် pixel dimension နဲ့ override လုပ်သည်။

Default (frame မရသေးချိန်):

| Parameter | Default တန်ဖိုး | အဓိပ္ပာယ် |
|---|---:|---|
| `image_width` | `640` px | ပုံအကျယ် |
| `image_height` | `480` px | ပုံအမြင့် |
| `principal_point_x` | `320.0` px | optical center x (`image_width / 2`) |
| `principal_point_y` | `240.0` px | optical center y (`image_height / 2`) |
| `focal_length` | `240.0` px | vertical FOV 90° အတွက် `image_height / 2` |
| `camera_to_body` | `diag(1, -1, -1)` | CV camera → PX4 FRD body rotation |

Actual runtime override — `BynCatchController::buildVisionPngConfig()`:

```cpp
const int frameWidth = status->frameWidth();
const int frameHeight = status->frameHeight();
if (frameWidth > 0 && frameHeight > 0) {
    config.image_width = frameWidth;
    config.image_height = frameHeight;
    config.principal_point_x = static_cast<double>(frameWidth) / 2.0;
    config.principal_point_y = static_cast<double>(frameHeight) / 2.0;
    // Upward video has a 90 degree vertical FOV.
    config.focal_length = static_cast<double>(frameHeight) / 2.0;
}
```

`frameWidth`/`frameHeight` သည် `BynCatchStatus` မှတစ်ဆင့်
`BynDroneDetector::_onVideoFrameChanged()` က video frame ရဲ့
`image.width()`/`image.height()` ကို သိမ်းထားတာဖြစ်သည်။
ထို့ကြောင့် QGC မှ လက်ခံရရှိသော video frame က `720 × 576` ဆိုလျှင် PNG config သည်-

```text
image_width        = 720
image_height       = 576
principal_point_x  = 360.0   (720 / 2)
principal_point_y  = 288.0   (576 / 2)
focal_length       = 288.0   (576 / 2)
camera_to_body     = [[1,  0,  0],
                      [0, -1,  0],
                      [0,  0, -1]]
```

ဖြစ်သည်။ လက်ရှိ run log ထဲတွင်-

```text
[BYN][FOLLOWER][PNG] init image=720x576 focal=288 N_png=4 ...
[BYN][FOLLOWER][PNG] begin_tracking state=INTERCEPT image=720x576 focal=288 png_only=1
```

ဟု ပေါ်နေခြင်းသည် ဤတန်ဖိုးများကို အသုံးပြုနေကြောင်း အတည်ပြုသည်။

#### Focal length ဘယ်လိုတွက်သလဲ

Pinhole camera model တွင် vertical focal length သည်-

```text
f_y = (image_height / 2) / tan(FOV_y / 2)
```

ဖြစ်သည်။ Upward video ရဲ့ vertical FOV ကို `FOV_y = 90°` ဟု
ယူထားသောကြောင့် `tan(45°) = 1` ဖြစ်ပြီး-

```text
f_y = image_height / 2
```

ဖြစ်သည်။ Square-pixel pinhole camera အနေဖြင့် `f_x = f_y` လည်း
တူသည်။ ထို့ကြောင့် 720×576 အတွက် `focal_length = 288 px` ဖြစ်သည်။

#### Principal point နှင့် ကိုဩဒိနိတ် frame

- Principal point ကို ပုံအလယ်တည့်တည့်ဟု သတ်မှတ်ထားသည်-
  `cx = image_width / 2`, `cy = image_height / 2`။
- Camera frame သည် **CV convention** ဖြစ်သည်-
  `+X` ညာဘက်၊ `+Y` အောက်ဘက်၊ `+Z` optical forward (မျက်မှန်ရှေ့)။
- Body frame သည် **PX4 FRD** ဖြစ်သည်-
  `+X` forward၊ `+Y` right၊ `+Z` down။
- Upward camera orientation အတွက် rotation သည်-

```text
R_c2b = camera_to_body = [[1,  0,  0],
                           [0, -1,  0],
                           [0,  0, -1]]
```

ဖြစ်သည်။ `VisionPngFollower` constructor က ဤ matrix ကို proper
rotation matrix (`R^T R = I`, `det(R) = +1`) ဟုတ်မဟုတ် validate
လုပ်ပြီး မဟုတ်ပါက error ပေးသည်။

- `position_body_m` / camera optical center တည်နေရာကို
  `camera_params.yaml` ထဲတွင် reference အဖြစ် မှတ်ထားသော်လည်း
  PNG ရဲ့ လက်ရှိ LOS တွက်ချက်မှုတွင် translation/lever-arm ကို
  မသုံးပါ။ PNG သည် rotation နှင့် attitude ကိုသာ သုံးသည်။

### $\color{cyan}{\text{2. PNG တွင် Camera Parameters များကို ဘယ်လိုသုံးသလဲ}}$

`myanmar_developer/byn_drone_follower/src/vision_png_follower.cpp`
ထဲတွင် camera parameters များကို အောက်ပါအတိုင်း သုံးသည်။

#### (၁) Pixel error တွက်ခြင်း

Detection bbox ရဲ့ center ကို optical center နှင့် နှိုင်းယှဉ်သည်-

```text
ex = (detect_x + detect_w / 2) - principal_point_x
ey = (detect_y + detect_h / 2) - principal_point_y
```

ဥပမာ 720×576 တွင် `principal_point = (360, 288)` ဖြစ်သည်။
`ex > 0` ဆိုတာ target က ပုံညာဘက်တွင်ရှိခြင်း၊ `ey < 0` ဆိုတာ
target က ပုံအပေါ်ဘက်တွင်ရှိခြင်း ဖြစ်သည်။

#### (၂) Camera-frame LOS vector ဖန်တီးခြင်း

```text
Nt = [ex, ey, focal_length]        (CV camera frame)
```

ထို့နောက် CV camera → PX4 body FRD → NED သို့ လှည့်သည်-

```text
Nt_body = R_c2b * Nt
Nt_ned  = R_body_to_ned * Nt_body
```

ဥပမာ `R_c2b = diag(1, -1, -1)` ဖြစ်လျှင်-

```text
Nt_body = [ex, -ey, -focal_length]   (forward, right, down)
```

ဖြစ်သည်။ CV optical axis `+Z_cv` သည် body FRD `-Z` (အပေါ်ဘက်) သို့
လှည့်သွားသဖြင့် upward camera ရဲ့ optical axis နှင့် ကိုက်ညီသည်။
`R_body_to_ned` ကို `BynVehicleAdapter` က roll/pitch/heading မှ
`Rz(yaw) * Ry(pitch) * Rx(roll)` ဖြင့် တွက်ထားသည်။

#### (၃) LOS angles နှင့် PNG desired angles

```text
rxy         = sqrt(Nt_ned.x^2 + Nt_ned.y^2)
LOS_angle_v = atan2(Nt_ned.z, rxy)   // elevation, NED Down positive
LOS_angle_z = atan2(Nt_ned.x, Nt_ned.y) // azimuth, North = 0, clockwise
```

LOS ပြောင်းလဲမှုအပေါ် PNG angle update ကို-

```text
diff_LOS_v = LOS_angle_v - last_LOS_angle_v
diff_LOS_z = LOS_angle_z - last_LOS_angle_z
lead_v = clamp(LOS_rate_v * lead_time_s, -15°..15°)
lead_z = clamp(LOS_rate_z * lead_time_s, -20°..20°)
d_v_angle_v = LOS_angle_v + lead_v
d_v_angle_z = LOS_angle_z + lead_z
```

ဖြင့် တွက်ပြီး azimuth lead ကို `±45°`၊ elevation lead ကို `±30°`၊
elevation command ကို `±45°` အတွင်း clamp လုပ်သည်။

#### (၄) Velocity command ထုတ်ခြင်း

```text
d_v = clamp(|V_aircraft| + d_gain, 2.0, horizontal_speed)   // 2.0 .. 6.0 m/s

vx_N = cos(d_v_angle_v) * sin(d_v_angle_z) * d_v
vy_E = cos(d_v_angle_v) * cos(d_v_angle_z) * d_v
vz_D = sin(d_v_angle_v) * d_v
```

Vertical command ကို `[-z_vel_max_speed_up, z_vel_max_speed_down]`
(`[-2.0, 1.5] m/s`) အတွင်း clamp လုပ်ပြီး PNG vertical (`70%`) နှင့်
vertical PID correction (`30%`) ကို `rom_vz_complementary_pid_ratio = 0.3`
ဖြင့် ပေါင်းသည်။ `USE_Vz_PID_CONTROL` အောက်တွင် PID အတွက်
attitude-compensated vertical error ကို-
`ey_ned = focal_length * tan(LOS_angle_v)` (မရနိုင်လျှင် `ey`)
ဟု focal length ကို အသုံးပြုပြီး တွက်သည်။

#### (၅) Image width ကိုလည်း အသုံးပြုသော နေရာ

Terminal altitude latch သည် `bbox_width / image_width >= stop_width_ratio`
ဖြစ်လျှင် `vz = 0` ကို session အတွက် latch လုပ်သည် (follower default `0.25`;
လက်ရှိ QGC demo config တွင် `1.0` ဖြစ်သဖြင့် latch မဖွင့်ပါ)။ ဤနေရာတွင်
`image_width` သည် runtime actual frame width (720×576 အတွက် 720)
ဖြစ်သည်။ Terminal climb-through သည်လည်း `bbox_width / image_width >=
terminal_climb_through_width_ratio` (`0.15`) သို့မဟုတ် `bbox_width / image_width >=
terminal_climb_through_centered_width_ratio` (`0.08`) နှင့် `|ex|`/`|ey|` က
half-image ရဲ့ `0.50` အတွင်းရှိလျှင် latch ဖြစ်ပြီး FOV guard descent bias/climb
scaling ကို ပိတ်သည်; center error `0.40` အတွင်း PNG climb အမြန်ဆုံးနှင့်
အနည်းဆုံး `1.0 m/s`၊ `0.75` နားရောက်လျှင် climb ရပ်၊ width/height `0.90` ကျော်
full-frame ဖြစ်လျှင်လည်း climb ရပ်သည်။
Horizontal approach shadow နှင့် valid-bbox boundary စစ်ဆေးမှုများတွင်လည်း
`image_width`/`image_height` ကို သုံးသည်။

### $\color{cyan}{\text{3. MuJoCo Simulator Models ရဲ့ Camera Parameters နှင့် နှိုင်းယှဉ်ခြင်း}}$

စစ်ဆေးထားသော path—

```text
/home/mr_robot/Desktop/Git/catchy_aerial_interception/src/mujoco_4-1-2_px4_1-17_sim/models
```

ထို directory အောက်ရှိ camera parameters များမှာ-

1. `models/catchy_with_x500_runner.xml` နှင့်
   `models/box_frame_catchy_drone.xml` ထဲက upward camera definition-

   ```xml
   <camera name="upward" mode="fixed" pos="0 0 0.435"
           quat="0 1 0 0" fovy="90"/>
   ```

   (ယခင် hardware-oriented offset မှာ `pos="0.85 0 0.435"` ဖြစ်သည်။
   လက်ရှိ simulation-only test အတွက် x/y=0 centered ကို သုံးနေသည်။)

2. `models/config/camera_params.yaml` ထဲက reference intrinsics-

   ```yaml
   mujoco_4-1-2_px4_1-17_sim:
     caddx_fpv_ratel_2: &caddx_fpv_ratel_2
       # Camera intrinsics (pixel focal length, PAL 720x576 digitized output)
       focal_length: 210.58
       image_width: 720
       image_height: 576
     mujoco_fake_cam: *caddx_fpv_ratel_2
   ```

3. Simulator video renderer / CLI—
   `rom_px4_mujoco_adapter/upward_video.py` က
   `mujoco.Renderer(self.model, height=self.height, width=self.width)` ဖြင့်
   render လုပ်ပြီး default က `640 × 480` ဖြစ်သည်။
   `rom_px4_mujoco_adapter/sitl_transport.py` ရဲ့ default ကလည်း
   `--video-width 640 --video-height 480 --video-fps 30` ဖြစ်သည်။
   လက်ရှိ tmuxinator command ကိုမူ
   `--video-width 720 --video-height 576 --video-fps 25` ဟု ပေးထားသည်။
   ထို့ကြောင့် QGC ဆီရောက်သော frame သည် `720 × 576` ဖြစ်သည်။

#### Comparison table

| အချက် | PNG runtime တွက်ချက်မှု | MuJoCo simulator အမှန်တကယ်သုံးနေမှု | တူ/မတူ |
|---|---|---|---|
| Image size | Actual QGC frame မှ ယူသည်; လက်ရှိ log `720×576` | tmuxinator `--video-width 720 --video-height 576`; renderer ကို `width=720, height=576` ပေးသည် | **တူသည်** |
| Vertical FOV | `90°` ဟု ယူထားသည် (`focal = H/2`) | XML `<camera ... fovy="90"/>` | **တူသည်** |
| Focal length | `f = image_height / 2 = 576/2 = 288 px` | Pinhole projection `f_y = (H/2)/tan(fovy/2) = 288/tan(45°) = 288 px`; square pixels `f_x = f_y = 288 px` | **တူသည်** |
| Principal point | `cx = W/2 = 360`, `cy = H/2 = 288` | MuJoCo pinhole rendering သည် image center ကို principal point ယူသည် | **တူသည်** |
| Camera orientation | `R_c2b = diag(1, -1, -1)` (CV → PX4 FRD); optical axis body-up | `quat="0 1 0 0"` (X ဝန်းကျင် 180°); XML comment `+X_cam = +X_body, +Y_cam = -Y_body, +Z_cam = -Z_body`, camera local `-Z` က body-up သို့ ကြည့်သည် | **တူသည်** |
| Optical center position | PNG LOS တွက်ချက်မှုတွင် translation မသုံး | Current simulation XML `pos="0 0 0.435"` (FLU); FRD သို့ပြောင်းလျှင် `[0.0, 0.0, -0.435]`; hardware design offset `0.85 0 0.435` ကို နောက်မှ ပြန်သုံးမည် | Reference တူသည်; PNG တွင် မသုံး |
| Lens distortion | မရှိဟု ယူသည် (pinhole) | MuJoCo pinhole camera; distortion မရှိ | **တူသည်** |
| `models/config/camera_params.yaml` ရဲ့ `focal_length: 210.58` | PNG က `288 px` သုံးသည် | ဒီ YAML ကို simulator code (`upward_video.py`, `sitl_transport.py`) က မဖတ်ပါ; `caddx_fpv_ratel_2` ရဲ့ analog PAL 720×576 reference အတွက်သာ ထားထားသည် (grep ဖြင့်စစ်လျှင် reference file ထဲမှာသာ တွေ့သည်) | **မတူပါ** (ဒါပေမဲ့ လက်ရှိ MuJoCo render မှာ အသုံးမပြု) |

#### အဓိကကောက်ချက်

- **လက်ရှိ MuJoCo simulator camera (upward, `fovy="90"`, render `720×576`) နှင့်
  PNG တွက်ထားသော camera parameters သည် တူပါသည်** —
  `image=720×576`, `focal=288 px`, principal point `(360, 288)`,
  upward orientation `R_c2b = diag(1, -1, -1)` တို့ ကိုက်ညီသည်။
- `models/config/camera_params.yaml` ထဲက `focal_length: 210.58` သည်
  **လက်တွေ့ CADDXFPV Ratel 2 analog PAL camera** အတွက် reference
  တန်ဖိုးဖြစ်ပြီး `fovy="90"` နှင့် မကိုက်ညီပါ။ ဒီ YAML ကို simulator
  renderer သို့မဟုတ် QGC BYN Catch runtime က မဖတ်သဖြင့် လက်ရှိ
  MuJoCo simulation အတွက် PNG ရဲ့ `288 px` သည် မှန်ကန်ပါသည်။
  (`myanmar_developer/byn_drone_follower/config/camera_params.yaml`
  ထဲမှာလည်း ထို 210.58 ကို reference အဖြေအဖြစ် ထည့်ထားပြီး QGC က
  `buildVisionPngConfig()` ထဲက တန်ဖိုးများကိုသာ သုံးသည်။)
- နောက်ပိုင်း **တကယ့် CADDXFPV Ratel 2 camera ကို** သုံးမည်ဆိုလျှင်
  90° FOV assumption နှင့် `focal = H/2` သည် လက်တွေ့ camera calibration
  (`fx = 210.58`, `fy = 227.37`, PAL 720×576) နှင့် မတူတော့ပါ။ ထို
  အခြေအနေတွင် calibration-based `fx/fy`, principal point နှင့် lens
  distortion ကို PNG config/calculation ထဲ ထည့်ရန် လိုအပ်မည်။
- စစ်ဆေးရန် log-

  ```text
  [BYN][FOLLOWER][PNG] init image=720x576 focal=288 ...
  [BYN][FOLLOWER][PNG] begin_tracking state=INTERCEPT image=720x576 focal=288 png_only=1
  ```

  `image` နှင့် `focal` တန်ဖိုးများသည် အထက်ဖော်ပြပါ runtime frame size
  နှင့် `focal = height / 2` ကို ကိုက်ညီနေကြောင်း တိုက်ရိုက်ပြသည်။

---

## $\color{red}{\text{Q2 — အခု Camera ရဲ့ Position က ဘယ်မှာလဲ။}}$

**Q:** လက်ရှိ MuJoCo model နဲ့ QGC PNG တွက်ချက်မှုထဲမှာ camera ရဲ့ position က
ဘယ်မှာသတ်မှတ်ထားသလဲ။

**A:**

### $\color{cyan}{\text{1. MuJoCo Model ထဲက Actual Camera Position}}$

လက်ရှိ active upward camera ကို
`src/mujoco_4-1-2_px4_1-17_sim/models/catchy_with_x500_runner.xml`
နှင့် `models/box_frame_catchy_drone.xml` နှစ်ခုလုံးတွင်
`capture_drone` body အောက်၌ အောက်ပါအတိုင်း သတ်မှတ်ထားသည်-

```xml
<camera name="upward" mode="fixed" pos="0 0 0.435"
        quat="0 1 0 0" fovy="90"/>
```

`pos="0 0 0.435"` သည် **`capture_drone` body frame (MuJoCo FLU: +X forward/north, +Y left, +Z up) အတွင်း body origin မှ အောက်ပါအကွာအဝေး** ဖြစ်သည်-

| ဝင်ရိုး | တန်ဖိုး | အဓိပ္ပာယ် |
|---|---:|---|
| `+X` | `0.0 m` | body center x/y=0 (လက်ရှိ simulation-only centered) |
| `+Y` | `0.0 m` | ဘေးတိုက် offset မရှိ (အလယ်တည့်တည့်) |
| `+Z` | `0.435 m` | body အပေါ်ဘက် (up) သို့ 0.435 m |

ထို body frame ကို **PX4 FRD (x forward, y right, z down)** သို့ ပြောင်းလဲလျှင်-
`+X` သည် forward အတိုင်း `0`, `+Y` သည် right အတိုင်း `0`,
`+Z` up သည် `-Z` down ဖြစ်သွားသဖြင့်-

```text
position_body_m (PX4 FRD) = [0.0, 0.0, -0.435] m
```

ဖြစ်သည်။ ဤတန်ဖိုးကို
`myanmar_developer/byn_drone_follower/config/camera_params.yaml` ထဲတွင်-

```yaml
byn_catch:
  # Optical centre in PX4 FRD body coordinates.
  # Simulation currently uses centered pos="0 0 0.435" in FLU, i.e.
  # (0.0, 0.0, -0.435) in FRD. Restore [0.85, 0.0, -0.435] with
  # range-based offset correction when building real hardware.
  position_body_m: [0.0, 0.0, -0.435]
```

ဟု reference အဖြစ် မှတ်ထားသည်။

မှတ်ချက်များ-

- XML ထဲက `pos="0 0 0.285"` သည် **comment ပြုလုပ်ထားသော အဟောင်း position** ဖြစ်ပြီး
  လက်ရှိတွင် မသုံးပါ။
- မူလ/hardware design တွင် camera ကို `pos="0.85 0 0.435"` သို့ `+X` ဘက်သို့
  `0.85 m` ရွှေ့ထားပြီး capture volume ကို မပိတ်ဆို့စေရန် ပြုလုပ်ထားသည်။
  လက်ရှိ simulation-only test အတွက်သာ centered `pos="0 0 0.435"` ကို
  ပြန်ထားခြင်းဖြစ်သည်။
- `cam_frame_x/y/z` ဆိုသော visual geoms များသည် optical center ကို ရှင်းလင်းစွာ
  မြင်နိုင်ရန် လက်ရှိတွင် `0.04, 0.04, ...` ဘက်သို့ visual-only အနေဖြင့်
  ရွှေ့ထားခြင်းဖြစ်ပြီး ၎င်းတို့သည် camera optical center မဟုတ်ပါ။
- MuJoCo model ရဲ့ `capture_drone` body ကို world ထဲမှာ ရွှေ့လိုက်လျှင် camera ၏
  world position သည်-

  ```text
  p_camera_world = p_body_world + R_body_world * [0, 0, 0.435]   (MuJoCo FLU)
  ```

  ဖြင့် ပြောင်းလဲသည်။ (Hardware offset ပြန်သုံးလျှင်
  `[0.85, 0, 0.435]` ကို ပြန်သုံးပါ။) ဥပမာ XML ထဲက ကနဦး
  `capture_drone pos="0 0 1.2"` နှင့် body rotation identity ဖြစ်လျှင်
  camera world position သည် `[0, 0, 1.635] m` ဖြစ်သည်။

### $\color{cyan}{\text{2. QGC PNG Calculation ထဲမှာ Camera Position ကို ဘယ်လိုသုံးသလဲ}}$

လက်ရှိ QGC PNG code မှာ camera position ကို **LOS တွက်ချက်မှုတွင်
တိုက်ရိုက်မသုံးသေးပါ**။

- `CameraConfig` (`include/byn/runtime.hpp`) တွင်
  `position_body_m` field ရှိပြီး struct default သည်
  `Eigen::Vector3d::Zero()` (= `[0, 0, 0]` m) ဖြစ်သည်။
  `load_camera_config()` က YAML မှ `position_body_m` ကို ဖတ်ပြီး
  key မပါလျှင် default `[0, 0, 0]` m ကိုပဲ ထားသည်။
  `myanmar_developer/byn_drone_follower/config/camera_params.yaml` ရဲ့
  `byn_catch` section ထဲတွင်တော့ `[0.0, 0.0, -0.435] m` ဟု
  သတ်မှတ်ထားသည်။ (Hardware design reference မှာ
  `[0.85, 0.0, -0.435] m` ဖြစ်သည်။)
- သို့သော် `apply_camera_config()` က `focal_length`, `image_width`,
  `image_height`, `principal_point_x/y`, `camera_to_body` တို့ကိုသာ
  `VisionPngConfig` သို့ copy လုပ်ပြီး `position_body_m` ကို မကူးပါ။
  `VisionPngConfig` ထဲတွင်လည်း camera position field မရှိပါ။
- `BynCatchController::buildVisionPngConfig()` သည် camera YAML ကို
  မဖတ်ဘဲ code ထဲက default နှင့် actual frame size ကိုသာ သုံးသည်။
- `VisionPngFollower::guidance_tick()` က-

  ```text
  Nt      = [ex, ey, focal_length]
  Nt_ned  = R_body_to_ned * R_c2b * Nt
  ```

  ဖြင့် LOS direction ကိုသာ တွက်ပြီး body origin မှ ထွက်သော ray အဖြစ်
  ယူထားသည်။ ထို့ကြောင့် QGC PNG တွက်ချက်မှုအရ camera position သည်
  **body origin နှင့် ထပ်နေသည် (offset = 0) ဟု ရိုးရိုးယူထား** ပြီး
  `position_body_m` သည် reference/config ထဲတွင်သာ ရှိပြီး
  guidance output ကို မထိခိုက်စေပါ။ (Hardware design offset
  `[0.85, 0, -0.435] m` ကို ပြန်သုံးသည့်အခါ Q3 correction ကို
  implement လုပ်ရန် လိုအပ်မည်။)
- အနာဂတ်တွင် target နှင့် အကွာအဝေးနည်းလာတဲ့အခါ camera offset ကြောင့်
  parallax/lever-arm correction လိုအပ်လာပါက `VisionPngConfig` ထဲသို့
  `position_body_m` ထည့်ပြီး camera မှ target သို့ vector ကို
  `p_target - p_camera_body` ဖြင့် တွက်ရန် လိုအပ်မည်။ လက်ရှိ code တွင်
  ထိုတွက်ချက်မှုကို မပြုလုပ်ထားပါ။

### $\color{cyan}{\text{3. အတိုချုပ်}}$

```text
MuJoCo XML (capture_drone body, FLU):  pos = [0.0, 0.0, +0.435] m  (current simulation-only)
                                              (original/hardware: [0.85, 0.0, +0.435] m)
PX4 FRD body reference:                position_body_m = [0.0, 0.0, -0.435] m  (current simulation-only)
QGC PNG current LOS math:              camera position = not applied (body origin ray)
```

ထို့ကြောင့် လက်ရှိ simulation camera ရဲ့ optical center သည်
**drone body origin ရဲ့ x/y center တွင်** ရှိပြီး အပေါ်ဘက် 0.435 m
offset ရှိသည်။ မူလ/hardware design တွင် forward 0.85 m (စုစုပေါင်း
offset vector `[0.85, 0, -0.435] m`) ဖြစ်ပြီး Q3 range-based correction
ကို ပြန်သုံးရန် စီစဉ်ထားသည်။ QGC PNG follower က camera position ကို
LOS calculation ထဲ မထည့်သွင်းသေးဘဲ rotation/orientation ကိုသာ
သုံးနေပါသည်။

---

## $\color{red}{\text{Q3 — Camera Position က Body Center နှင့် ကွာနေတော့ Ray Origin ကို ဘယ်လိုကိုင်တွယ်သင့်သလဲ။}}$

**Q:** Camera က body center မှာ မရှိဘဲ `0.85 m` forward / `0.435 m` up ကွာနေပါတယ်။
အခု PNG က ray ကို center (body origin) ကနေ ထွက်သလို တွက်နေတယ်။
Camera optical center ကနေ ray ထွက်တဲ့အတိုင်း ဘယ်လိုပြင်သင့်လဲ၊ ဘယ်လို
approach လုပ်သင့်လဲ။

**A:**

### $\color{cyan}{\text{1. ပြဿနာရဲ့ အမှန်တကယ် သက်ရောက်မှု}}$

Detection ရဲ့ pixel `(x, y, w, h)` က camera optical center မှ မြင်ရတဲ့
**direction (bearing)** ကို ပေးသည်။ လက်ရှိ PNG code က-

```text
ex, ey = bbox center - principal point
Nt      = [ex, ey, focal_length]        // direction in camera frame
Nt_ned  = R_body_to_ned * R_c2b * Nt    // direction in NED
```

ဖြင့် **direction ကိုသာ** လှည့်ပြီး ray ရဲ့ origin ကို body origin မှာ
ရှိသည်ဟု ရိုးရိုးယူထားသည်။ ဒါကြောင့်-

- Pixel က ပေးတဲ့ camera-frame direction သည် အမှန်ပါသည်။
- ဒါပေမယ့် target ရဲ့ body origin နှင့် နှိုင်းယှဉ်ထားတဲ့ direction/position
  ကို တွက်တဲ့အခါ camera offset ကို ထည့်မတွက်ရင် မှားသွားမည်။
- Camera offset vector ရဲ့ အကွာအဝေးက
  `sqrt(0.85² + 0.435²) ≈ 0.955 m` ဖြစ်ပြီး MuJoCo capture frame ရဲ့
  half-size `±0.75 m` နှင့် ဆက်စပ်နေတဲ့ အကွာအဝေးဖြစ်သည်။
- Target က camera optical axis ပေါ်တည့်တည့် (image center) ရှိပြီး target
  range `ρ` ဖြစ်လျှင် camera ray ကနေ target သို့ အကွာအဝေးက `ρ` ဖြစ်ပြီး
  body origin မှ target သို့ vector က `r_cb + ρ u_b` ဖြစ်သည်။
  ထို vector ရဲ့ direction သည် camera ray direction နှင့် အောက်ပါအတိုင်း
  ကွာသည် (target camera axis ပေါ်ရှိရင်)-

  ```text
  angle bias ≈ atan2(0.85, ρ + 0.435)
  ```

  - `ρ = 10 m` → ခန့်မှန်း `4.7°`
  - `ρ = 2 m` → ခန့်မှန်း `19.2°`
  - `ρ = 1 m` → ခန့်မှန်း `30.6°`

  `focal = 288 px` ဆိုတော့ `1° ≈ 5 px` ဖြစ်သဖြင့် အနီးကပ်အချိန်မှာ
  ဒီအမှားက အလွန်ကြီးမားသည်။
- အထူးသဖြင့် **image center တည့်တည့်မှာ target ရှိပြီး target က
  camera အပေါ်ဘက်တည့်တည့်ရှိနေလျှင်** လက်ရှိ PNG က vertical command
  (`vz`) ကိုသာ ထုတ်ပြီး horizontal command ကို မထုတ်ပါ။ ဒါကြောင့်
  drone body က camera ရဲ့ အောက်နောက်ဘက် offset မှာ ကျန်နေပြီး target ကို
  body center/capture frame နဲ့ မထိမီလွဲသွားနိုင်သည်။
- Yaw control ကလည်း raw pixel error `ex_` ကို တိုက်ရိုက်သုံးထားသဖြင့်
  camera က body center မှ ကွာနေတဲ့ lever-arm ကြောင့် target ပတ်လည်
  yaw လုပ်တဲ့အခါ မလိုအပ်တဲ့ horizontal error/phantom yaw error ဖြစ်နိုင်သည်။
  ဒါကို PNG LOS correction နဲ့ သီးခြားစစ်ဆေးရမည်။

အရေးကြီးတဲ့ ခွဲခြားချက်- လက်ရှိ PNG ရဲ့ ရည်ရွယ်ချက်က “target ကို camera
image center မှာ ထားပြီး camera ကို target ဆီ မောင်းခြင်း” သာဖြစ်လျှင်
direction တွက်ချက်မှုက မှန်နေပြီး camera က target ဆီ ရောက်မည်။ ဒါပေမယ့်
drone body/capture frame ကို target ဆီ မောင်းချင်တာဖြစ်လျှင် camera offset
ကို မဖြစ်မနေ ထည့်တွက်ရမည်။ လက်ရှိ model မှာ capture frame က body center
ပတ်လည်မှာ ရှိပြီး camera က forward `0.85 m` တွင်ရှိသောကြောင့် body-center
correction လုပ်သင့်သည်။

### $\color{cyan}{\text{2. မှန်ကန်သော Geometry — Camera Ray မှ Body-to-Target Vector သို့}}$

Camera optical center ကို body FRD မှာ အောက်ပါအတိုင်းထားပါ-

```text
r_cb = [0.85, 0.0, -0.435]^T   // body FRD, meters
```

Detection pixel အတွက် pixel error က-

```text
ex = (x + w/2) - principal_point_x
ey = (y + h/2) - principal_point_y
n_c = [ex, ey, focal_length]^T
u_c = n_c / ||n_c||             // camera optical center မှ unit ray
```

CV camera frame မှ body FRD သို့ rotation က `R_c2b`:

```text
u_b = R_c2b * u_c               // unit ray direction in body FRD
```

Target သည် camera optical center မှ slant range `ρ` (meter) အကွာတွင်ရှိလျှင်
target ရဲ့ body FRD position သည်-

```text
p_target_body = r_cb + ρ * u_b
```

ဖြစ်သည်။ ထို့နောက် NED သို့လှည့်လျှင်-

```text
p_target_ned = R_body_to_ned * p_target_body
```

ဖြစ်သည်။ PNG guidance မှာ လက်ရှိ `Nt_ned` နေရာတွင်
`p_target_ned` (သို့မဟုတ် unit vector `p_target_ned / ||p_target_ned||`) ကို
ထည့်ပြီး LOS angles ကို တွက်သင့်သည်-

```text
rxy         = hypot(p_target_ned.x, p_target_ned.y)
LOS_angle_v = atan2(p_target_ned.z, rxy)
LOS_angle_z = atan2(p_target_ned.x, p_target_ned.y)
```

ထို့နောက် လက်ရှိ PNG angle update, lead clamp, velocity command များကို
ဆက်သုံးနိုင်သည်။ `ρ → ∞` ဖြစ်လျှင် `p_target_body` direction သည်
`u_b` နှင့် တူလာသဖြင့် Correction သည် အလိုလို ပျောက်သွားမည်။
Target အနီးကပ်လာလျှင် Correction ပိုကြီးလာမည်။

Depth `Z_c` (camera optical axis တစ်လျှောက် depth) ကို သိလျှင်
အလားတူ equivalent formula က-

```text
p_target_body = r_cb + R_c2b * [Z_c * ex / focal,
                                 Z_c * ey / focal,
                                 Z_c]^T
ρ = Z_c * ||n_c|| / focal
```

ဖြစ်သည်။ `r_cb` သည် body frame မှာ သတ်မှတ်ထားတာဖြစ်သောကြောင့်
drone က yaw/pitch/roll လုပ်လျှင် camera position ကလည်း body နှင့်အတူ
လှည့်သွားသည်။ ထို့ကြောင့် `r_cb` ကို `R_body_to_ned` နဲ့ မလှည့်မီ
body frame ထဲမှာပဲ ထည့်ပြီးမှ တစ်ခါတည်း NED သို့ လှည့်ရမည်။

### $\color{cyan}{\text{3. Monocular Camera မှာ Range ρ ကို ဘယ်လိုရမလဲ}}$

အခက်အခဲက pixel တစ်ခုတည်းက direction ကိုသာပေးပြီး range ကို
တိုက်ရိုက်မပေးခြင်းဖြစ်သည်။ လက်တွေ့ရွေးချယ်နိုင်တဲ့ နည်းလမ်းများ-

#### နည်းလမ်း A — Target ရဲ့ 3D Position/Telemetry ရှိလျှင် (အကောင်းဆုံး)

Target ရဲ့ NED/local position ကို MAVLink telemetry, motion capture,
သို့မဟုတ် simulator ground truth မှ တိုက်ရိုက်ရနိုင်လျှင်
`p_target_ned - p_body_ned` ကို တိုက်ရိုက်သုံးနိုင်သည်။
Camera offset ကို သီးခြားတွက်စရာမလိုဘဲ တိကျဆုံးဖြစ်သည်။
ဒါပေမယ့် လက်ရှိ BYN Catch မှာ target telemetry မရှိဘဲ detector/bbox
တစ်ခုတည်းသာ ရှိသဖြင့် ဒါကို primary method အဖြစ် မသုံးနိုင်ပါ။

#### နည်းလမ်း B — Bbox Size မှ Range ခန့်မှန်းခြင်း (လက်တွေ့အသုံးများဆုံး)

Target ရဲ့ physical width `W_target` (m) ကို သိလျှင် pinhole model အရ-

```text
Z_c ≈ focal_length * W_target / bbox_width_px
```

သို့မဟုတ် physical height `H_target` ကိုသိလျှင်-

```text
Z_c ≈ focal_length * H_target / bbox_height_px
```

ဖြင့် ခန့်မှန်းနိုင်သည်။ ထို့နောက် `ρ = Z_c * ||n_c|| / focal` ဖြင့်
slant range ပြောင်းနိုင်သည်။

လက်တွေ့လုပ်ရမည့်အချက်များ-

- `target_width_m`/`target_height_m` ကို config ထဲ ထည့်ပါ။
  MuJoCo simulation အတွက် runner model ရဲ့ geometry ကို တိုင်းထားသော
  တန်ဖိုးကို သုံးနိုင်သည်။ တကယ့် target အတွက် ကြိုတင်တိုင်းထားသော
  nominal size လိုအပ် မည်ဖြစ်ပြီး target orientation ကြောင့် width/height
  ပြောင်းနိုင်သည်ကို သတိထားပါ။
- Width နဲ့ height နှစ်ခုလုံးမှ ခန့်မှန်းပြီး ယုံကြည်ရတဲ့တစ်ခုကို
  ရွေးပါ (သို့မဟုတ် median/average လုပ်ပါ)။ Target က rotate လုပ်နေလျှင်
  width/height ကို အမြဲမယုံပါနဲ့။
- Range estimate ကို low-pass filter (ဥပမာ EMA) လုပ်ပြီး
  `ρ_min ≤ ρ ≤ ρ_max` အတွင်း clamp လုပ်ပါ။
- Detection lost, bbox invalid, bbox က image edge နဲ့ ထိနေခြင်း၊
  width/height ရုတ်တရက်ကြီးထွားခြင်းတို့ဖြစ်လျှင် range ကို
  မသုံးပါနဲ့။ နောက်ဆုံး valid range ကို timeout တစ်ခုအထိ ထိန်းထားပြီး
  timeout ကျော်လျှင် offset correction ကို ပိတ်ပစ်ခြင်း/previous
  behavior သို့ ပြန်ခြင်း စသည့် safe fallback ထားပါ။
- `ρ` ကို 0 သို့ negative မဖြစ်စေရန် guard လုပ်ပါ။

#### နည်းလမ်း C — Bearing-only Filter (EKF/UKF) ဖြင့် Relative Position ခန့်မှန်းခြင်း

Bbox scale က ဆူညံနေလျှင် target ရဲ့ relative position/velocity ကို
filter state အဖြစ်ထားပြီး-

- Measurement 1: pixel bearing ray `u_c` (direction)
- Measurement 2: bbox width/height မှ ခန့်မှန်း range (scale)
- Process model: own vehicle velocity/attitude + target constant-velocity model

ဖြင့် EKF/UKF သုံးနိုင်သည်။ ဒါက implementation ပိုကြီးသော်လည်း
bbox noise များတဲ့ real camera အတွက် ပိုကြာရှည်ခံသည်။
အစပိုင်းမှာ နည်းလမ်း B (bbox range + filter) နဲ့ စပြီး လိုအပ်မှ
နည်းလမ်း C ကို တိုးသင့်သည်။

#### နည်းလမ်း D — Range မရှိလျှင် ဘာလုပ်မလဲ

Range မရှိဘဲ exact body-center correction လုပ်လို့မရပါ။
ရွေးချယ်စရာများ-

- Target က အလွန်ဝေးနေချိန် (`ρ >> 0.955 m`) တွင် offset correction က
  သေးငယ်သဖြင့် လက်ရှိ camera-ray direction ကို ဆက်သုံးနိုင်သည်။
- အနီးကပ်ချိန်မှာ range မရှိဘဲ ခန့်မှန်းလို့မရသည့်အတွက်
  “image center မှာ target ထားရင် body က offset အတိုင်း လွဲမည်” ကို
  လက်ခံရမည်၊ သို့မဟုတ် camera ကို body center နှင့် ပိုနီးအောင်
  physical mount ပြောင်းခြင်း စဉ်းစားရမည်။
- Range မရှိစဉ် fixed nominal range ကို ခန့်မှန်းသုံးခြင်းက
  အမှန်တကယ်ထက် ပိုဆိုးနိုင်သဖြင့် range-valid flag နှင့်
  conservative fallback ထားသင့်သည်။

### $\color{cyan}{\text{4. QGC/PNG Code မှာ ဘယ်လိုပြင်သင့်လဲ (အဆင့်လိုက်)}}$

#### အဆင့် ၁ — Camera Position ကို Config ထဲ ထည့်ပါ

- `VisionPngConfig` (`include/byn/vision_png_follower.hpp`) ထဲသို့
  `Eigen::Vector3d camera_position_body_m` ထည့်ပါ။
  Default က `[0.85, 0.0, -0.435]` (လက်ရှိ XML နှင့် ကိုက်ညီသည်)။
- `apply_camera_config()` (`src/runtime.cpp`) က
  `config.camera_position_body_m = camera.position_body_m;` ကို
  ထည့်ပါ။ လက်ရှိ code တွင် `position_body_m` ကို မကူးထားပါ။
- `BynCatchController::buildVisionPngConfig()` က camera position ကို
  သတ်မှတ်ပါ။ XML နှင့် code config နှစ်နေရာ မကွဲပြားစေရန်
  single source of truth ထားပါ။ Log ထဲမှာ
  `camera_pos=(0.85,0,-0.435)` ကို PNG init log နှင့်အတူ ထုတ်ပါ။

#### အဆင့် ၂ — Range Estimator နှင့် Corrected Vector

- `target_width_m` (နှင့် လိုအပ်လျှင် `target_height_m`) ကို config ထဲ
  ထည့်ပါ။
- Detection တစ်ခုရတိုင်း `Z_c`/`ρ` ကို bbox size မှ တွက်ပြီး
  filter/clamp/validity flag ထားပါ။
- `guidance_tick()` ထဲတွင်-

  ```text
  ex, ey    = pixel error
  n_c       = [ex, ey, focal]
  u_c       = n_c / ||n_c||
  u_b       = R_c2b * u_c
  p_t_body  = r_cb + rho * u_b
  p_t_ned   = R_body_to_ned * p_t_body
  ```

  ကို တွက်ပြီး `Nt_ned` နေရာတွင် `p_t_ned` ကို သုံးပါ။
- Debug log ထဲမှာ အနည်းဆုံး `rho`, `raw_ray_angle`, `corrected_angle`,
  `cam_offset_angle` ကို ကြည့်နိုင်အောင် ထည့်ပါ။
- Yaw PID အတွက် `ex_` ကို raw pixel error အတိုင်း ဆက်သုံးမလား၊
  body-center target vector မှ ပြန်တွက်ထားသော effective horizontal
  bearing error ကို သုံးမလားဆိုတာကို သီးခြားဆုံးဖြတ်ပါ။
  Capture frame ကို body center မှာ ထားမည်ဆိုလျှင် yaw error ကိုလည်း
  corrected body-to-target horizontal direction နှင့် ကိုက်ညီအောင်
  ပြောင်းရမည်။ မပြောင်းဘဲ LOS vector ကိုပဲ ပြင်လျှင် near-range
  yaw coupling ကြောင့် မလိုအပ်တဲ့ lateral/yaw လှုပ်ရှားမှု ရှိနိုင်သည်။
  ပြောင်းပြီးနောက် simulation မှာ yaw gain/limit ကို ပြန်စစ်ပါ။

#### အဆင့် ၃ — Simulation Validation

- MuJoCo ground truth ဖြစ်တဲ့ `data.cam_xpos`, target body position,
  `data.cam_xmat` ကို သုံးပြီး pixel ray နဲ့ corrected `p_t_body` ကို
  တိုက်စစ်ပါ။
- `test_guidance.cpp` မှာ အောက်ပါ test များ ထည့်ပါ-
  1. `camera_position_body_m = 0` ဆိုလျှင် လက်ရှိ test အားလုံး မပြောင်းလဲ။
  2. Offset camera နဲ့ target က camera optical axis ပေါ်တည့်တည့်
     `ρ = 2 m` မှာရှိလျှင် body-to-target vector မှာ forward `0.85 m`
     component ပါပြီး velocity command က forward + climb ဖြစ်သည်။
  3. `ρ` ကြီးလာလျှင် corrected direction က raw ray direction နှင့်
     ပြန်လည်နီးကပ်လာသည်။
  4. `ρ` မရှိ/negative/NaN ဖြစ်လျှင် safe fallback သို့ ရောက်သည်။
     `||p_t_body||` သုညနီးပါးမဖြစ်စေရန် guard ရှိသည်။
- Sim run တွင် `rho`, raw/corrected angle, target-to-body offset တို့ကို
  ကြည့်ပြီး camera LOS မဟုတ်ဘဲ **body/capture center က target အောက်သို့
  ရောက်ကြောင်း** စစ်ဆေးပါ။

### $\color{cyan}{\text{5. အကြံပြုချက် အတိုချုပ်}}$

1. **လက်ရှိ camera-ray direction ကို မှန်ကန်တဲ့ bearing အဖြစ် ဆက်သုံးပါ** —
   ဒါပေမယ့် ray origin ကို body origin လို့ မယူပါနဲ့။
2. **`r_cb = [0.85, 0, -0.435] m` ကို `VisionPngConfig` ထဲ ထည့်ပြီး**
   `p_target_body = r_cb + ρ * (R_c2b * u_c)` ဖြင့် body-to-target vector
   ကို တွက်ပါ။
3. **Range `ρ` ကို bbox size/known target size မှ ခန့်မှန်း filter လုပ်ပြီး**
   (သို့မဟုတ် target telemetry ရှိလျှင် တိုက်ရိုက်ယူပြီး) corrected
   `p_target_ned` ကို PNG LOS/guidance ထဲ ထည့်ပါ။
4. **Camera position ကို hardcode မထားဘဲ config/XML တစ်နေရာတည်းက**
   ထိန်းပါ။ Range invalid ဖြစ်လျှင် safe fallback ထားပါ။
5. **Yaw PID နှင့် capture-center alignment ကို simulator မှာ သီးခြား
   validate လုပ်ပါ** — LOS vector ပြင်ရုံနဲ့ yaw lever-arm coupling အားလုံး
   မပြေလည်နိုင်ပါ။

အနှစ်ချုပ်-

```text
လက်ရှိ:  ray direction = camera ray; origin = body origin (မှား/မပြည့်စုံ)
ပြင်ရန်:  p_target_body = r_cb + ρ * (R_c2b * normalize([ex, ey, f]))
          p_target_ned  = R_body_to_ned * p_target_body
          LOS/PNG = direction of p_target_ned (body origin မှ target သို့)
```

ဒီလိုလုပ်ခြင်းဖြင့် camera offset ရဲ့ သက်ရောက်မှုကို range နှင့်အညီ
မှန်ကန်စွာ ဖယ်ရှားနိုင်ပြီး target ဝေးချိန်တွင် လက်ရှိ behavior နှင့်
နီးကပ်စွာ ဆက်လက်အလုပ်လုပ်မည်ဖြစ်သည်။

---

## $\color{red}{\text{Q4 — Camera ကို x=0 ပြန်ထားလျှင် PNG အဆင်ပြေမည်ဆိုသော်လည်း Catch Volume ထဲဝင်လာသော Drone နှင့် Collision ဖြစ်မည်မဟုတ်လား။}}$

**Q:** Q3 မှာ ပြောထားတဲ့ software correction များကို မလုပ်သေးဘဲ
camera optical ray ထွက်တဲ့နေရာကို `x=0` ပြန်ထားလိုက်ရင် PNG က
အဆင်ပြေသွားမှာပါ။ ဒါပေမယ့် catch volume ထဲဝင်လာတဲ့ drone နဲ့
collision ဖြစ်မှာမဟုတ်လား။

**A:**

> **Current model note:** ဆုံးဖြတ်ချက်အရ လက်ရှိ simulation XML ကို
> `pos="0 0 0.435"` (centered) သို့ ပြောင်းထားပြီး `camera_params.yaml`
> ရဲ့ `position_body_m` ကိုလည်း `[0.0, 0.0, -0.435]` သို့ ပြင်ထားသည်။
> အောက်ပါ analysis သည် `0.85 m` offset/hardware design အတွက်
> ရှင်းလင်းချက်ဖြစ်ပြီး real build မှာ ပြန်သုံးရန် ဖြစ်သည်။

### $\color{cyan}{\text{1. အတိုချုပ် အဖြေ}}$

**ဟုတ်ပါတယ် — ကွက်တိအနေအထားကို ပြန်ထားခြင်းက PNG ပိုင်းကို
ရိုးရှင်းစေနိုင်သော်လည်း physical capture/real hardware အတွက်
collision နှင့် near-range occlusion အန္တရာယ် ရှိပါတယ်။**
ဒါပေမယ့် လက်ရှိ MuJoCo model မှာ `<camera>` element ကို `x=0`
ပြောင်းရုံနဲ့ **MuJoCo physics collision အသစ် မဖြစ်ပါ** —
ဘာကြောင့်ဆိုတော့ MuJoCo camera သည် collision geom မဟုတ်လို့ပါ။
ဒါပေမယ့် လက်တွေ့ hardware နဲ့ realistic model အတွက် ဒါဟာ
မလုံခြုံတဲ့ ဖြေရှင်းနည်းဖြစ်ပြီး၊ simulation မှာလည်း target က
camera နေရာကို ဖြတ်သွားတဲ့အခါ visual occlusion/bbox ပြဿနာ
ရှိလာနိုင်ပါတယ်။

### $\color{cyan}{\text{2. MuJoCo Model ထဲမှာ ဘာတွေ collision ဖြစ်နေသလဲ}}$

လက်ရှိ `models/catchy_with_x500_runner.xml` / `box_frame_catchy_drone.xml`
ထဲမှာ-

| Element | Position / လုပ်ဆောင်ချက် | Collision |
|---|---|---|
| `camera name="upward"` | လက်ရှိ simulation `pos="0 0 0.435"`, `fovy="90"` (hardware original `0.85 0 0.435`) | Camera element သည် collision **မရှိပါ** |
| `top_pod` | `pos="0 0 0.40"`, optical centre အောက် sensor pod (visual) | `contype="0" conaffinity="0"` — visual only, runner ဖြတ်သွားနိုင်ရန် |
| `center_hub` | body center electronics | `contype="0" conaffinity="0"` — collision မရှိ |
| capture frame posts/bars, arms | `x,y = ±0.75` ပတ်လည်၊ arms `±0.83` | Collision ရှိသည် (ပတ်လည်ဘောင်) |
| `cam_frame_x/y/z` | `pos≈0.04` visual markers (current centered camera) | `contype="0" conaffinity="0"` — visual only |
| `net_rope_*`, `net_pocket_*` | အောက်ဘက် pocket visuals | `contype="0" conaffinity="0"` — visual only |
| `runner_body` | Runner ၏ အလယ် box `0.177×0.177×0.025` | `contype="1" conaffinity="1"` — **တစ်ခုတည်းသော colliding runner geom** |

Capture ဖြစ်ပုံကို `rom_px4_mujoco_adapter/runner_drone.py` ရဲ့
`_is_inside_capture_zone()` က ဆုံးဖြတ်သည် (physical contact မဟုတ်ဘဲ
scripted zone)-

```python
rel = catcher_rot.T @ (self.position - catcher_pos)
return (
    abs(rel[0]) <= 0.70
    and abs(rel[1]) <= 0.70
    and -1.00 <= rel[2] <= -0.30
)
```

ဆိုတော့ capture zone သည် body center ရဲ့ **အောက်ဘက်**
`z = -0.30 .. -1.00 m` ဖြစ်ပြီး `x,y = ±0.70 m` အတွင်းဖြစ်သည်။
Capture ဖြစ်လျှင် runner ကို `capture_offset_local` ဖြင့် body အောက်
pocket slot (`z = -0.65 m`) ကို ရွှေ့ပေးသည်။

ထို့ကြောင့် XML comment ထဲက-

```text
Moved forward along +X (body/north axis) to keep capture volume clear; y=0.
```

နှင့်-

```xml
<!-- Optional top mount/sensor pod: visual-only so a runner entering from
     above can pass through the open centre of the capture box. -->
```

တို့သည် အဓိပ္ပာယ်တူပြန်နေခြင်းဖြစ်သည် — capture လုပ်ငန်းစဉ်မှာ
runner က body အလယ်တည့်တည့် (open centre) ကို အပေါ်မှ အောက်သို့
ဖြတ်သွားပြီး အောက်ဘက် pocket zone ထဲ ရောက်တဲ့အခါ capture ဖြစ်တာပါ။
ဒါကြောင့် camera ကို `x=0, y=0` (central axis) ပြန်ထားရင် camera/pod ဟာ
ထို runner ဖြတ်သွားမည့် လမ်းကြောင်းရဲ့ အလယ်တည့်တည်းမှာ ရောက်နေမည်။

### $\color{cyan}{\text{3. x=0 ပြန်ထားလျှင် ဘာဖြစ်မလဲ}}$

#### (က) MuJoCo Physics (လက်ရှိ XML အတိုင်း)

- `<camera>` ကို `pos="0 0 0.435"` စသည်ဖြင့် `x=0` ပြောင်းရုံဖြင့်
  MuJoCo contact/collision အသစ် မဖြစ်ပါ။ Camera သည် non-physical
  sensor/render view ဖြစ်သည်။
- `top_pod` ကိုလည်း `contype="0" conaffinity="0"` ထားထားတာကြောင့်
  runner က central pod/camera နေရာကို ဖြတ်သွားနိုင်သည်။
- ထို့ကြောင့် “MuJoCo sim မှာ collision မဖြစ်ဘူး” ဆိုတာက
  physics အနေအထားအရ မှန်ပါတယ် — ဒါပေမယ့် အောက်ပါ ပြဿနာတွေ
  ကျန်ရှိပါတယ်။

#### (ခ) Target က Camera ရဲ့ ရှေ့ကို ဖြတ်သွားခြင်း / Occlusion

Runner သည် catcher ရဲ့ အပေါ်မှ အောက်သို့ central axis ကနေ
ရွေ့လျားလာတာဖြစ်လို့ camera က `x=0, y=0` မှာရှိရင်-

- Runner သည် camera နှင့် အတိအကျ ထပ်တူ/ဖြတ်သွားတဲ့အချိန်မှာ
  camera frame ထဲမှာ runner က အလွန်ကြီးလာပြီး frame တစ်ခုလုံးကို
  ဖုံးသွားနိုင်သည်။
- Bbox width သည် ရုတ်တရက် အလွန်ကြီးလာပြီး `stop_width_ratio` ကို 0.25
  ပြန်ထားလျှင် altitude latch ကို စောစောလှုပ်နှိုးနိုင်သည် (demo တွင် 1.0
  ထားသဖြင့် ပိတ်ထားသည်)၊ သို့မဟုတ် detector က
  target ကို လုံးဝမမြင်တော့ဘဲ vision loss/coast/hover ထဲ ဝင်နိုင်သည်။
- ထို့ကြောင့် PNG က “ray origin center ဖြစ်လို့ အဆင်ပြေတယ်” ဆိုတာက
  အကွာကနေ ချဉ်းကပ်တဲ့အဆင့်မှာသာ မှန်ပြီး၊ terminal capture လုပ်တဲ့
  အခိုက်အတန့်မှာ near-field occlusion ကြောင့် မြင်ကွင်းမရှိတော့တဲ့
  ပြဿနာ ဖြစ်လာနိုင်သည်။

#### (ဂ) လက်တွေ့ Hardware နှင့် Collision

တကယ့် drone မှာ camera သည် lens + housing + mounting pod အစစ်အမှန်
ရှိသည်။ Camera ကို central axis `x=0` မှာ ပြန်ထားရင်-

- အပေါ်မှ ဝင်လာသော target drone နဲ့ camera housing/pod သည်
  **အမှန်တကယ် collision** ဖြစ်နိုင်သည်။
- Capture script/zone က runner ကို capture အဖြစ် သတ်မှတ်တာက
  `rel.z <= -0.30` ရောက်မှသာဖြစ်တာမို့ collision က capture မတိုင်မီ
  ဖြစ်နိုင်သည်။
- Collision ဖြစ်ရင် target drone ကို လွဲသွားစေနိုင်သည်၊ catcher ရဲ့
  attitude/position ကို နှောင့်ယှက်နိုင်သည်၊ camera/lens ကို ချိုးနိုင်သည်။
- ထို့ကြောင့် simulation မှာ `<camera>` element ကို `x=0` ထားပြီး
  collision မဖြစ်တာကို “လက်တွေ့လည်း collision မဖြစ်ဘူး” လို့ မယူဆ
  သင့်ပါ။ Camera housing ကို colliding geom အဖြစ် ထည့်လိုက်တာနဲ့
  `runner_body` (`contype=1, conaffinity=1`) နဲ့ ချက်ချင်း contact
  ဖြစ်လာမည်။

#### (ဃ) `x=0` ဖြစ်သော်လည်း Offset လုံးဝ မပျောက်သေးခြင်း

- `x=0` လုပ်ရင် forward offset `0.85 m` ပျောက်သွားသော်လည်း
  `z=+0.435 m` (optical axis တစ်လျှောက် အပေါ်ဘက် offset) ကျန်နေသေးသည်။
- Target သည် image center/camera optical axis ပေါ် တည့်တည့်ရှိရင်
  ထို vertical offset က direction ကို မပြောင်းစေသော်လည်း target က
  image ထဲမှာ ဘေးတိုက် offset ရှိလာရင် camera-to-target direction နှင့်
  body-to-target direction သည် အနည်းငယ် ကွာနေမည်။
- ထို့ကြောင့် PNG ရဲ့ offset ပြဿနာကို အပြည့်အဝ မဖြေရှင်းနိုင်ဘဲ
  “အလယ်တည့်တည့် target” အတွက်သာ ပိုကောင်းစေမည်။
- Offset ကို တကယ်သုညဖြစ်စေရန် `pos="0 0 0"` လုပ်ရမည်ဖြစ်သော်လည်း
  ၎င်းသည် body center/electronics hub အတွင်းသို့ ဝင်သွားမည်ဖြစ်ပြီး
  hardware အတွက် လုံးဝ မဖြစ်နိုင်ပါ။

### $\color{cyan}{\text{4. ဘယ်လိုလုပ်သင့်သလဲ — အကြံပြုချက်}}$

#### အကြံပြုချက် ၁ (အကောင်းဆုံး) — Camera ကို လက်ရှိနေရာမှာထားပြီး Q3 Correction ကို Implement လုပ်ပါ

- XML camera ကို `pos="0.85 0 0.435"` အတိုင်း ထားပါ — capture volume
  ရဲ့ အပြင်ဘက်မှာရှိပြီး runner ဖြတ်သွားမည့် central path ကို
  မပိတ်ဆို့ပါ။
- `VisionPngConfig` ထဲ `camera_position_body_m = [0.85, 0, -0.435]`
  ထည့်ပြီး Q3 ပြောထားတဲ့ `p_target_body = r_cb + ρ u_b` correction
  ကို range estimator နဲ့အတူ သုံးပါ။
- ဒါက PNG က body/capture center ကို target ဆီမောင်းနိုင်မည်ဖြစ်ပြီး
  camera ကို capture path ထဲ ရွှေ့စရာမလိုပါ။

#### အကြံပြုချက် ၂ — `x=0` ကို ခဏတာ Simulation Test အတွက်သာ သုံးမည်ဆိုလျှင်

- MuJoCo မှာ camera element ကို `x=0` ပြောင်းပြီး PNG baseline ကို
  စမ်းနိုင်သည်။ လက်ရှိ physics မှာ camera collision မရှိသဖြင့်
  contact အသစ် မဖြစ်ပါ။
- ဒါပေမယ့် အောက်ပါတို့ကို တစ်ခါတည်း ပြင်ပါ-
  - သက်ဆိုင်ရာ `cam_frame_x/y/z` visual geoms များကို optical center
    အသစ်အောက် ရွှေ့ပါ (မရွှေ့လျှင် visualization မှားနေမည်)။
  - `myanmar_developer/byn_drone_follower/config/camera_params.yaml`
    ရဲ့ `position_body_m` ကို `[0.0, 0.0, -0.435]` သို့ ပြောင်းပါ။
    (နောက်ပိုင်း Q3 correction ကို enable လုပ်ရင် ဒီတန်ဖိုး မှန်ရမည်။)
  - Test ပြီးပါက `pos="0.85 0 0.435"` ကို ပြန်ထားပြီး final design ကို
    Q3 correction နဲ့ ဆက်လုပ်ပါ။
- `x=0` ကို final hardware/simulation design အဖြစ် မသတ်မှတ်ပါနဲ့။
  Capture zone ထဲ target ဖြတ်သွားချိန် occlusion/bbox/visual clip
  နဲ့ real-hardware collision အန္တရာယ် ရှိနေမည်။

#### အကြံပြုချက် ၃ — Camera ကို Camera Housing Collision မပါဘဲ စမ်းခြင်းသည် လှည့်စားနိုင်သည်

- Simulation မှာ `top_pod`/`camera` ကို visual-only ထားထားတာကြောင့်
  runner က central camera position ကို ဖြတ်သွားနိုင်သည်။
- ထို့ကြောင့် “sim မှာ collision မဖြစ်ဘူး” ဆိုတာကို physical safety
  အထောက်အထားအဖြစ် မယူပါနဲ့။ လိုအပ်လျှင် camera/pod ကို
  colliding geom (`contype=1`, `conaffinity=1`) အဖြစ် စမ်းသပ်ထည့်ကြည့်ပြီး
  capture မတိုင်မီ runner collision ဖြစ်နိုင်ကြောင်း စစ်ဆေးနိုင်သည်။

### $\color{cyan}{\text{5. နိဂုံး}}$

- **PNG ကို ရိုးရှင်းစေရန် camera ကို `x=0` ပြန်ထားခြင်းသည်
  simulation physics မှာ collision မဖြစ်စေသော်လည်း** capture volume
  ထဲ target ဖြတ်သွားချိန် camera occlusion/bbox ပြဿနာနှင့်
  real-world camera/lens collision အန္တရာယ်ကို ဖန်တီးပေးသည်။
- **အကောင်းဆုံးဖြေရှင်းချက်မှာ camera ကို လက်ရှိ `x=0.85` နေရာမှာ
  ထားပြီး Q3 ရဲ့ software correction ကို သုံးခြင်းဖြစ်သည်။**
  ဒါကသာ PNG ကို body/capture center အတွက် မှန်ကန်စေပြီး
  catch volume ကိုလည်း မပိတ်ဆို့စေပါ။
- `x=0` ကို ခဏတာ diagnostic baseline test အတွက်သာ သုံးပြီး
  config/log/visual markers များကို ကိုက်ညီအောင် ပြင်ကာ နောက်ဆုံး
  design ကို လက်ရှိ camera position + corrected geometry နဲ့ ပြန်သုံးပါ။
