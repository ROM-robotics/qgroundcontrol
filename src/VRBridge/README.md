# VR Bridge (QGroundControl)

Toolbar VR indicator and dialog for the standalone `meta-vr-qgcs` OpenXR
companion app (`myanmar_developer/meta_vr_qgcs` submodule). The submodule's
`dist/meta-vr-qgcs-*.AppImage` is copied into the QGC build directory as
`meta-vr-qgcs.AppImage` and installed next to QGroundControl (`usr/bin`).

## Usage

1. Fly View toolbar → click the **VR** indicator.
2. Check/edit the companion executable, optional profile, and video source
   (`QGC Video View` by default, or `Direct stream`) in the dialog.
3. Leave **Auto-start WiVRn server if not running** checked (default) to let
   QGC start WiVRn before launching the companion.
4. Click **Start VR**. The dialog shows the companion state/message, OpenXR
   runtime/session, WiVRn status, MAVLink link age, video state and fps.
5. **Stop VR** ends the OpenXR session without killing the helper process;
   **Recenter** re-docks the video quad; **Refresh** queries status.
6. Closing QGC sends `quit` to the helper process (then terminates it if needed).

The button uses the `--qgc-managed` contract from
`meta_vr_qgcs/docs/qgc_bridge.md`: JSON status lines on stdout plus the Unix
control socket (`status`, `start`, `stop`, `recenter`, `quit`).

## WiVRn and AppImage launch

When `Start VR` is pressed:

1. If auto-start is enabled, `pgrep -x wivrn-server` (and the runtime
   `wivrn/comp_ipc` socket) checks whether WiVRn is already running.
2. If not running:
   - Flatpak installs are detected with `flatpak info io.github.wivrn.wivrn` and
     started with `flatpak run --command=wivrn-server io.github.wivrn.wivrn
     --early-active-runtime`.
   - Otherwise a native `wivrn-server` from `PATH` is started with
     `--early-active-runtime`.
   - If neither is available the dialog shows `Not found; start WiVRn manually`
     and the companion still starts in `waiting-runtime` state.
3. QGC starts the companion with `QProcess`. AppImage executables automatically
   get `APPIMAGE_EXTRACT_AND_RUN=1` (unless already set) so they work in
   sessions where FUSE mounting is denied. WiVRn is left running when QGC exits;
   QGC only stops the OpenXR companion process it launched.

## MAVLink forwarding

`Start VR` enables QGC's **MAVLink forwarding** fact if it is off, reads the
configured `forwardMavlinkHostName` (default `localhost:14445`), and passes the
matching local listen address to the helper as `--mavlink-listen`. The dialog
shows the effective listen address and a warning when the forward host is not
local.

## Video source

The dialog has a **Video source** selector:

1. **QGC Video View** (default) — QGC mirrors the active Video View
   `QVideoSink` into a local shared-memory ring buffer and passes
   `--video-source qgc --video-shm /dev/shm/qgc-vr-video-<uid>-<pid>.shm` to
   `meta-vr-qgcs`. UVC (`/dev/video*`), RTSP, UDP/H.264/H.265 and other QGC
   video receivers all work without opening the device/stream a second time.
   `Video URI` and `Video pipeline` are disabled in this mode.
2. **Direct stream** — the companion opens its own GStreamer source. Resolution
   order:
   1. `Video pipeline` field (forwarded as `--video-pipeline`).
   2. `Video URI` field (forwarded as `--video-uri`).
   3. QGC's Video Settings RTSP URL when both fields are empty.

Active QML video outputs register their sinks through `VRVideoSinkBinding`
(main stream loader and UVC; thermal overlay is not mirrored). CPU pixel
conversion runs on the GUI thread so each `QVideoFrame` is released immediately
(avoiding Qt's RHI `toImage()` path); orientation normalization and
shared-memory writes run on a worker thread while only the newest pending frame
is kept, so slow consumers drop frames rather than delaying the GUI.

Shared-memory layout (version 1, both sides must match):

- 4096-byte header plus 3 sparse slots of 4096×4096×4 bytes each.
- Header magic `0x51475652` (`QGVR`), version `1`, slot size `64 MiB`,
  pixel format `1` (RGBA8888).
- Each slot has `sequence`, `width`, `height`, `stride`, `pixelFormat`,
  `timestampNs`; readers verify `sequence` before and after copying and retry
  if the writer reused the slot.
- `meta-vr-qgcs` scales the source resolution to its profile `video.width` ×
  `video.height` swapchain size and reports `video_state: "live WxH (QGC)"`.
  The status is read directly from the shared-memory header, so it shows live
  even while OpenXR initialization is waiting for the WiVRn headset connection.
- **Bounding boxes and VR trigger**: while BYN Catch runs, the bridge publishes
  `BynCatchStatus` detections, tracked box, frame sequence and flags into the
  optional overlay header extension (offset 512, inside the 4096-byte header).
  The VR companion composites the boxes/aim pointer onto the video and writes
  controller-trigger selections into the trigger mailbox (offset 3072). The
  controller polls that mailbox every 20 ms and feeds the selected box/sequence
  into `BynCatchStatus.beginTracking()`, with the same edge-margin rejection as
  the QML overlay.

## Settings and environment

Persisted under the `QSettings` group `VRBridge`:

- `executablePath`
- `configPath`
- `videoSourceMode` (`qgc` default or `direct`)
- `videoUri`
- `videoPipeline`
- `autoStartWivrn` (`true` default)

Environment overrides for first-run defaults:

- `META_VR_QGCS_BIN`
- `META_VR_QGC_PROFILE`

Default executable lookup order: `META_VR_QGCS_BIN`,
`QStandardPaths::findExecutable("meta-vr-qgcs")`, the bundled
`meta-vr-qgcs.AppImage` next to QGroundControl or in the build directory
parent, local source/submodule builds, then the compile-time
`QGC_META_VR_QGCS_DEFAULT_BIN` fallback (the submodule AppImage when present).

## Files

- `VRBridgeController.h/.cc` — QML singleton, QProcess/QLocalSocket controller,
  QSettings persistence, MAVLink forwarding resolution, video source mode,
  WiVRn auto-start and AppImage launch environment.
- `VideoFrameCpuConvert.h` — direct CPU plane conversion (YUYV/UYVY/YUV420P/
  NV12/RGB) to BGR888 without `QVideoFrame::toImage()`.
- `VRVideoBridge.h/.cc` — active QVideoSink selection, worker-thread
  orientation normalization, and shared-memory ring writer.
- `src/Toolbar/VRVideoSinkBinding.qml` — registers an active VideoOutput sink
  with `VRBridgeController` (and the BYN detector sink).
- `src/Toolbar/VRBridgeIndicator.qml` — toolbar status dot/label and dialog opener.
- `src/Toolbar/VRBridgeDialog.qml` — start/stop/recenter controls, Video source
  selector, WiVRn auto-start checkbox, and status UI.
- `src/Toolbar/CMakeLists.txt` — `QGC_ENABLE_VR` option (default `ON`;
  `-DQGC_ENABLE_VR=OFF` builds without the VR video bridge, toolbar UI, and
  companion bundle), discovers `myanmar_developer/meta_vr_qgcs/dist/
  meta-vr-qgcs-*.AppImage`, copies it into `${CMAKE_BINARY_DIR}/meta-vr-qgcs.AppImage`,
  and installs it as `usr/bin/meta-vr-qgcs.AppImage`.
