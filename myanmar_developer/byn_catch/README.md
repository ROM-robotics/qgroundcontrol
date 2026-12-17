# BYN Catch

Custom "BYN Catch" flight-mode action for QGroundControl (UI + QML controller).

## What it does now

- Adds a **BYN Catch** item to the flight mode selector UI (fallback append in toolbar selectors).
- BYN Catch is only enabled when:
  - an active vehicle exists
  - the vehicle is flying
  - current flight mode is **Hold** or **Loiter**
- When clicked, `BynCatchController.qml`:
  1. captures current vehicle position as orbit center
  2. sends a guided orbit command (`MAV_CMD_DO_ORBIT`) with **500 m radius** and **5 turns** requested
  3. tracks actual progress around the center by monitoring vehicle GPS bearing/position
  4. commands **RTL** only after **5 full turns** are completed

## Files

- `BynCatchController.qml` - QML state machine/controller for BYN Catch
- `../../src/Toolbar/FlightModeIndicator.qml` - toolbar integration (main indicator)
- `../../src/Toolbar/FlightModeMenuIndicator.qml` - toolbar integration (menu indicator)
- `../../src/Vehicle/Vehicle.h/.cc` - extended `guidedModeOrbit(...)` to pass `orbits` and `velocityMps`

## PX4 v1.17 note

PX4 v1.17 Orbit mode (`FlightTaskOrbit`) accepts `DO_ORBIT` but does **not** auto-complete after `param4` (turn count).
Because of that, this implementation does **not** rely on a fixed 45s timer for completion. Instead it:

- commands the orbit
- counts completed revolutions locally from vehicle position updates around the orbit center
- sends RTL when accumulated angle >= 5 turns

A long failsafe timeout is kept only as a safety fallback (not the normal completion condition).

## ArduPilot note

The UI placeholder/mode entry exists for ArduPilot firmware plugins too, but the maneuver behavior depends on vehicle support for guided orbit/DO_ORBIT and telemetry.
The turn-count tracking is done on the QGC side from vehicle position updates.

## Where to view logs

- QGC UI: **Analyze Tools > MAVLink Inspector** (live telemetry), **Analyze Tools > MAVLink Console** (vehicle console), **Analyze Tools > Log Download** (onboard logs)
- QGC app logs (Linux): `~/.local/share/QGroundControl/Logs/`
- PX4 onboard logs: download `.ulg` then review in Flight Review / ULog tools
