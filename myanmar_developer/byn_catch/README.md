# BYN Catch

Custom "BYN Catch" flight-mode action for QGroundControl (UI + QML controller).

## What it does now

- Adds a **BYN Catch** item to the flight mode selector UI (fallback append in toolbar selectors).
- BYN Catch is only enabled when:
  - an active vehicle exists
  - the vehicle is flying
- Other flight modes (e.g. Position/Stabilize/Loiter etc.) are fine as long as the vehicle is flying: BYN Catch can be started in those cases.
- Clicking BYN Catch opens a confirmation dialog (`BynCatchConfirmDialog.qml`) where the operator can edit:
  - orbit radius in meters (default **200 m**)
  - number of turns (default **1**)
  - failsafe timeout in minutes (default **10 min**)
  - orbit speed remains fixed at **1 m/s**
  - a warning is shown at the bottom of the dialog when the estimated orbit time (2π × radius × turns / speed) exceeds the configured failsafe timeout, since failsafe could trigger RTL before the turns complete
- BYN Catch starts only after pressing **Confirm**; Cancel does nothing.
- When confirmed, `BynCatchController`:

  1. captures current vehicle position as orbit center
  2. sends a guided orbit command (`MAV_CMD_DO_ORBIT`) with the confirmed radius and turns (1 m/s)
  3. tracks actual progress around the center by monitoring vehicle GPS bearing/position
  4. commands **RTL** (Smart RTL if the vehicle supports it) only after the requested turns are completed

## Drone detection overlay

While BYN Catch is running, `BynDroneDetectionsOverlay.qml` attaches a `BynDroneDetector` to the active video output and runs the `byn_drone_detector` YOLO model on incoming frames in a worker thread. Detected drones are drawn as green bounding boxes over the video, including the UVC/`/dev/video9` source. Detection stops and boxes are cleared as soon as BYN Catch stops.

- The shared running state is exposed by the `BynCatchStatus` QML singleton.
- The detector searches for `model/yolov5/drone_v1200.onnx` via `BYN_DRONE_DETECTOR_MODEL_PATH`, the source-tree default, or a copy next to the built executable.
- The build copies the model and required bundled runtime libraries into the build tree so the binary can resolve them without relying on the container source mount.

## Files

- `BynCatchController.{h,cc}` - C++ controller for BYN Catch
- `BynCatchStatus.{h,cc}` - shared BYN Catch running state
- `BynDroneDetector.{h,cc}` - threaded YOLO detector controller for video frames
- `../../src/Toolbar/BynDroneDetectionsOverlay.qml` - green bounding-box overlay
- `../../src/Toolbar/BynCatchConfirmDialog.qml` - confirmation dialog with radius/turns/speed inputs
- `../../src/Toolbar/FlightModeIndicator.qml` - toolbar integration (main indicator)
- `../../src/Toolbar/FlightModeMenuIndicator.qml` - toolbar integration (menu indicator)
- `../../src/FlyView/FlightDisplayViewVideoOutput.qml` - stream video output overlay attachment
- `../../src/FlyView/FlightDisplayViewUVC.qml` - UVC video output overlay attachment
- `../../src/Vehicle/Vehicle.h/.cc` - extended `guidedModeOrbit(...)` to pass `orbits` and `velocityMps`

## PX4 v1.17 note

PX4 v1.17 Orbit mode (`FlightTaskOrbit`) accepts `DO_ORBIT` but does **not** auto-complete after `param4` (turn count).
Because of that, this implementation does **not** rely on a fixed 45s timer for completion. Instead it:

- commands the orbit
- counts completed revolutions locally from vehicle position updates around the orbit center
- sends RTL (Smart RTL when supported) when accumulated angle >= 1 turn

A long failsafe timeout is kept only as a safety fallback (not the normal completion condition).

## ArduPilot note

The UI placeholder/mode entry exists for ArduPilot firmware plugins too, but the maneuver behavior depends on vehicle support for guided orbit/DO_ORBIT and telemetry.
The turn-count tracking is done on the QGC side from vehicle position updates.

## Where to view logs

- QGC UI: **Analyze Tools > MAVLink Inspector** (live telemetry), **Analyze Tools > MAVLink Console** (vehicle console), **Analyze Tools > Log Download** (onboard logs)
- QGC app logs (Linux): `~/.local/share/QGroundControl/Logs/`
- PX4 onboard logs: download `.ulg` then review in Flight Review / ULog tools
