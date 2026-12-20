# $\color{#00c853}{\text{BYN Catch}}$

Custom **BYN Catch** flight-mode workflow for QGroundControl: orbit search or manual position search, operator click-to-track, PX4 Offboard velocity/yaw-rate handoff, and PNG-only vision pursuit using the bundled `byn_drone_detector` and `byn_drone_follower` libraries.

## $\color{red}{\text{Flight workflow}}$

1. Select **BYN Catch** from the flight-mode selector while an armed/flying vehicle is active.
2. The confirmation dialog preserves the existing defaults:
   - orbit radius: **200 m**
   - turns: **1**
   - failsafe timeout: **10 min**
   - orbit speed: fixed **1 m/s**
   - the warning label appears when the estimated orbit time exceeds the failsafe timeout
   - **Position search (manual flight, no orbit)** checkbox: checked by default; when checked, orbit radius/turns are disabled and the vehicle is not commanded to orbit
   - BYN Catch starts only after pressing **Confirm**
3. `BynCatchController` runs the selected search mode:
   - **Orbit search**: starts guided orbit (`MAV_CMD_DO_ORBIT`) and locally counts revolutions around the captured center until the operator clicks a detected drone box (catch handoff) or the requested turns complete (failsafe RTL path).
   - **Position search**: skips `MAV_CMD_DO_ORBIT` and turn counting; the aircraft remains in its current flight mode so the operator can fly/position it manually while the detection overlay stays active. Failsafe timeout still triggers RTL, and cancelling during search leaves the current flight mode unchanged.
4. While BYN Catch is running, the active Video View source (UVC `/dev/video9`, QtMultimedia, or streamed video output) feeds the shared `BynDroneDetector` worker. YOLO detections are drawn as green boxes.
5. Clicking a green box selects the exact displayed frame sequence/box snapshot:
   - the selected box turns red immediately,
   - `LightTracker` is initialized from that exact frame snapshot,
   - orbit turn counting is suspended,
   - the controller starts `CATCH_HANDOFF`.
6. Handoff:
   - seeds a `SET_POSITION_TARGET_LOCAL_NED` velocity stream from current vehicle NED velocity with `yaw_rate = 0` at 25 Hz,
   - warms up for 200 ms,
   - requests PX4 Offboard via the firmware plugin (`MAV_CMD_DO_SET_MODE`),
   - waits for Offboard confirmation (timeout/rejection aborts into Hold),
   - blends from the seed velocity to the `byn_drone_follower` / PNG output over 0.4 s.
7. Tracking (`CATCH_TRACKING`):
   - tracker observations are converted to the shared `byn::DetectionObservation` contract and pushed into `VisionPngFollower`,
   - control ticks run at ~200 Hz, guidance ticks at ~40 Hz, and setpoints stream at 25 Hz,
   - upward-camera geometry comes from the MuJoCo camera (`quat="0 1 0 0"`):
     `+X_cam=+X_body`, `+Y_cam=-Y_body`, `+Z_cam=-Z_body`, CV optical axis points body-up,
   - camera intrinsics are overridden at catch start with the actual frame dimensions and centred principal point (640x480/90° vertical FOV -> focal ≈ 240 px),
   - upward camera locks yaw rate to zero (`yaw_control_enabled=false`) because yaw is optical-axis roll rather than target centering,
   - upward-camera FOV guard (`fov_guard_enabled=true`) throttles climb when the target is far from image center and adds a gentle descent bias to keep it inside the frame,
   - terminal climb-through (`terminal_climb_through_enabled=true`, unconditional width ratio `0.15`, or centered early latch at width ratio `0.08` with `|ex|`/`|ey|` within `0.50` of half-image, minimum climb `1.0 m/s`) latches for the rest of the catch session, disables that descent bias and FOV climb scaling, and allows full PNG climb while centered (`center_full_ratio=0.40`), throttles/stops climb as center error approaches `center_stop_ratio=0.75` so horizontal control can re-center instead of pushing the runner out of frame or onto the capture-frame edge, and stops climb for a near-full-frame bbox (`saturation_ratio=0.90` on both width and height) to prevent a runaway climb.
8. Vision loss:
   - keeps Offboard active and retains the coast velocity until the coast timeout (0.10 s),
   - then publishes `(0, 0, 0, 0)` and remains in `HOVER_LOST`,
   - stops detector/tracker/overlay at `HOVER_LOST`,
   - yaw search and return to Orbit are disabled.
9. Altitude hold latch (disabled for the catch demo):
   - the follower still supports `bbox_width / image_width >= stop_width_ratio` vertical latching,
   - QGC demo config sets `stop_width_ratio = 1.0` so `vz` is not zeroed at `0.25` and PNG can climb all the way to capture,
   - horizontal PNG and yaw control remain active.
10. Ground-truth caught (`CAUGHT`):
    - simulator runner reports capture into `/tmp/byn_catch_capture.json` (`BYN_CATCH_CAPTURE_FILE` overrides on both simulator and QGC),
    - QGC polls the file, sets `BynCatchController.caught` / `BynCatchStatus.caught` and state `CAUGHT`,
    - detector/tracker/overlay stop, PNG guidance stops, and zero-velocity setpoints keep streaming in Offboard while the controller requests `Position` mode,
    - on `Position` confirmation the stream stops, cleanup returns to `IDLE`, and the operator can fly manually in `Position` mode,
    - CSV stays open through `HOVER_LOST`, then always logs one final row with `caught=1` and `caught_time_s` before saving and stopping (`reason=caught`).
11. Stop/cancel:
    - clears the tracker/red overlay and stops detection,
    - requests Hold while continuing a zero-velocity setpoint stream,
    - waits for Hold confirmation (or confirmed exit from Offboard) before stopping the stream,
    - never stops the stream abruptly while the vehicle is still in Offboard.
12. Failsafe timeout remains the RTL path; active catch streams zero until RTL/Offboard exit is confirmed, then stops streaming.

## $\color{red}{\text{Search modes}}$

| Mode | Command during search | Turn counting | Operator controls vehicle? | Failsafe | Cancel during search |
|---|---|---|---|---|---|
| Orbit Search (default) | `MAV_CMD_DO_ORBIT` | Yes | Orbit command controls path | RTL | Requests Hold |
| Position Search | None | No | Yes — current Position/Hold mode with RC/QGC | RTL | Leaves current flight mode unchanged |

In both modes the detection overlay and click-to-catch handoff are identical; clicking a green box that touches or sits within the 1% frame-edge margin shows a warning dialog and is rejected (detections/gating are unchanged). Otherwise the controller enters `CATCH_HANDOFF`, seeds the NED velocity stream, requests Offboard, confirms it, and blends into PNG tracking.

## $\color{red}{\text{Firmware abstraction}}$

`FirmwarePlugin` provides guided velocity-control virtuals (no PX4 `if` branches in the controller):

- `supportsGuidedVelocityControl`
- `enterGuidedVelocityControl`
- `isGuidedVelocityControlActive`
- `sendGuidedVelocityYawRate`
- `leaveGuidedVelocityControl`

`PX4FirmwarePlugin` implements Offboard mode switching and encodes `SET_POSITION_TARGET_LOCAL_NED` with `MAV_FRAME_LOCAL_NED`, velocity fields only, and yaw-rate control. APM and generic plugins default to unsupported, so BYN Catch is disabled for those vehicles.

## $\color{red}{\text{Vision/guidance internals}}$

- `BynDroneDetector` keeps a bounded recent-frame cache keyed by frame sequence so click-to-track initializes from the exact clicked frame.
- LightTracker gating is adaptive: small/far boxes use a 1% edge margin, 10% image center-jump limit, 1.6x size-ratio limit, and strict out-of-bounds; large/close boxes (>=15% image dimension) relax these limits proportionally to the box size so capture is not aborted near the frame edge.
- `BynCatchStatus` is the QML singleton vision hub; the overlay consumes it and maps normalized boxes through `VideoOutput.contentRect` for both `PreserveAspectFit` and `PreserveAspectCrop`.
- Ground-truth caught comes from the MuJoCo runner bridge (`sitl_transport.py` writes the capture JSON after `RunnerDrone` enters the capture zone); QGC only consumes it as a simulator/demo signal.
- Threading: one detector/LightTracker worker thread, latest-observation mailbox protected by a mutex, steady-clock normalized timestamps validated by `VisionPngFollower::on_detection`.
- RL/BC policy output is intentionally disabled (`USE_GG_28_BC_STEP_7_MLP_V4_PPO=0`); guidance is PNG-only.
- Follower config defaults live in `myanmar_developer/byn_drone_follower/config/vision_png_params.yaml` and `camera_params.yaml`.

## $\color{red}{\text{Files}}$

- `BynCatchController.{h,cc}` - orbit search, handoff, tracking/coast/hover/caught state machine, Hold/RTL transitions
- `BynCatchStatus.{h,cc}` - shared BYN Catch running/vision/tracker state
- `BynDroneDetector.{h,cc}` - threaded YOLO detector + LightTracker worker
- `BynVehicleAdapter.{h,cc}` - `byn::Follower` adapter over QGC `Vehicle` facts and firmware plugin setpoint stream
- `../../src/Toolbar/BynDroneDetectionsOverlay.qml` - green detections, click selection, red tracked box, aspect-correct mapping
- `../../src/Toolbar/BynCatchConfirmDialog.qml` - confirmation dialog
- `../../src/Toolbar/FlightModeIndicator.qml` / `FlightModeMenuIndicator.qml` - toolbar integration
- `../../src/FlyView/FlightDisplayViewVideoOutput.qml` / `FlightDisplayViewUVC.qml` / `FlightDisplayViewQtMultimedia.qml` - overlay attachment
- `../../src/FirmwarePlugin/FirmwarePlugin.{h,cc}` / `PX4/PX4FirmwarePlugin.{h,cc}` - guided velocity-control virtuals
- `../../src/Vehicle/Vehicle.{h,cc}` / `VehicleSupports.{h,cc}` - Q_INVOKABLE wrappers and capability
- `../../src/Toolbar/CMakeLists.txt` - builds/links detector + follower libraries and copies models/runtime assets

## $\color{red}{\text{Build/runtime notes}}$

- `byn_drone_follower` no longer requires external Eigen3/yaml-cpp headers; it embeds the small math subset it uses and a minimal YAML reader.
- LightTracker models (`lighttrack_init.onnx`, `lighttrack_update.onnx`), YOLO model, and bundled runtime libs are copied into the build tree by `src/Toolbar/CMakeLists.txt`.
- Follower unit tests (`byn_pid_test`, `byn_logger_test`, `byn_runtime_test`, `byn_guidance_test`) cover upward-camera geometry, coast/hover behavior, altitude latch, camera config, and YAML loading.
- Demo capture reporting uses `/tmp/byn_catch_capture.json` by default; set `BYN_CATCH_CAPTURE_FILE` in both simulator and QGC environments to override the path.
