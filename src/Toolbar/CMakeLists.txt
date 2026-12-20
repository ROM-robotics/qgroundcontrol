# Debug-only colored ROM logs for detector/LightTracker/BYN Catch.
# Set OFF (or remove) for release builds.
option(QGC_ROM_DEBUG "Enable ROM_DEBUG colored logs for BYN Catch/detector/LightTracker" ON)

# BYN Catch PNG CSV logging. This is independent of QGC_ROM_DEBUG so release
# builds can disable colored debug logs while still recording CSV data.
option(QGC_BYN_CSV_LOG "Enable BYN Catch PNG CSV logging" ON)

# Enable the Meta VR bridge, VR UI, and bundled meta-vr-qgcs companion.
# Configure with -DQGC_ENABLE_VR=OFF to build QGC without VR.
option(QGC_ENABLE_VR "Enable Meta VR bridge, VR toolbar UI, and bundled VR companion" ON)

set(_qgc_vr_sources
    ${CMAKE_SOURCE_DIR}/src/VRBridge/VRBridgeController.h
    ${CMAKE_SOURCE_DIR}/src/VRBridge/VRBridgeController.cc
)
if(QGC_ENABLE_VR)
    list(APPEND _qgc_vr_sources
        ${CMAKE_SOURCE_DIR}/src/VRBridge/VRVideoBridge.h
        ${CMAKE_SOURCE_DIR}/src/VRBridge/VRVideoBridge.cc
    )
endif()

qt_add_library(ToolbarModule STATIC)

qt_add_qml_module(ToolbarModule
    URI QGroundControl.Toolbar
    VERSION 1.0
    RESOURCE_PREFIX /qml
    QML_FILES
        ArmedIndicator.qml
        BatteryIndicator.qml
        BynCatchConfirmDialog.qml
        BynDroneDetectionsOverlay.qml
        EscIndicator.qml
        EscIndicatorPage.qml
        FlightModeIndicator.qml
        FlightModeMenuIndicator.qml
        FlyViewToolBar.qml
        FlyViewToolBarIndicators.qml
        GCSControlIndicator.qml
        GimbalIndicator.qml
        GPSIndicator.qml
        GPSIndicatorPage.qml
        GPSResilienceIndicator.qml
        JoystickIndicator.qml
        MainStatusIndicator.qml
        MainStatusIndicatorOfflinePage.qml
        ModeIndicator.qml
        MultiVehicleSelector.qml
        ParameterDownloadProgress.qml
        PlanViewToolBar.qml
        RCRSSIIndicator.qml
        RemoteIDIndicator.qml
        RemoteIDIndicatorPage.qml
        RTKGPSIndicator.qml
        SelectViewDropdown.qml
        SignalStrength.qml
        TelemetryRSSIIndicator.qml
        VehicleGPSIndicator.qml
        VehicleMessageList.qml
        VRBridgeDialog.qml
        VRBridgeIndicator.qml
        VRVideoSinkBinding.qml
    SOURCES
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchController.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchController.cc
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchStatus.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchStatus.cc
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynDroneDetector.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynDroneDetector.cc
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynVehicleAdapter.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynVehicleAdapter.cc
        ${_qgc_vr_sources}
    NO_PLUGIN
)

find_package(OpenCV REQUIRED)

set(BYN_DRONE_DETECTOR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector"
    "${CMAKE_BINARY_DIR}/byn_drone_detector"
)

set(BYN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_follower"
    "${CMAKE_BINARY_DIR}/byn_drone_follower"
)

target_include_directories(ToolbarModule PRIVATE
    ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch
    ${CMAKE_SOURCE_DIR}/src/VRBridge
    ${CMAKE_SOURCE_DIR}/src/Settings
    ${OpenCV_INCLUDE_DIRS}
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/Camera
    ${CMAKE_SOURCE_DIR}/src/Comms
    ${CMAKE_SOURCE_DIR}/src/FactSystem
    ${CMAKE_SOURCE_DIR}/src/FirmwarePlugin
    ${CMAKE_SOURCE_DIR}/src/MAVLink
    ${CMAKE_SOURCE_DIR}/src/MAVLink/LibEvents
    ${CMAKE_SOURCE_DIR}/src/MAVLink/Signing
    ${CMAKE_SOURCE_DIR}/src/Utilities/Logging
    ${CMAKE_SOURCE_DIR}/src/Vehicle
    ${CMAKE_SOURCE_DIR}/src/Vehicle/FactGroups
    ${CMAKE_BINARY_DIR}
    ${CMAKE_BINARY_DIR}/_deps/mavlink-build/include/mavlink
    ${CMAKE_BINARY_DIR}/_deps/mavlink-build/include/mavlink/${QGC_MAVLINK_DIALECT}
)

set(_qgc_vr_compile_definitions)
if(QGC_ENABLE_VR)
    set(QGC_META_VR_QGCS_SUBMODULE_DIR "${CMAKE_SOURCE_DIR}/myanmar_developer/meta_vr_qgcs")
    set(QGC_META_VR_QGCS_APPIMAGE_SOURCE "")
    if(EXISTS "${QGC_META_VR_QGCS_SUBMODULE_DIR}/dist")
        file(GLOB _qgc_meta_vr_appimages "${QGC_META_VR_QGCS_SUBMODULE_DIR}/dist/meta-vr-qgcs-*.AppImage")
        if(_qgc_meta_vr_appimages)
            list(SORT _qgc_meta_vr_appimages)
            list(GET _qgc_meta_vr_appimages -1 QGC_META_VR_QGCS_APPIMAGE_SOURCE)
        endif()
    endif()
    if(QGC_META_VR_QGCS_APPIMAGE_SOURCE)
        set(QGC_META_VR_QGCS_DEFAULT_BIN_VALUE "${QGC_META_VR_QGCS_APPIMAGE_SOURCE}")
    else()
        set(QGC_META_VR_QGCS_DEFAULT_BIN_VALUE "${QGC_META_VR_QGCS_SUBMODULE_DIR}/build/meta-vr-qgcs")
    endif()
    list(APPEND _qgc_vr_compile_definitions
        QGC_ENABLE_VR
        QGC_META_VR_QGCS_DEFAULT_BIN="${QGC_META_VR_QGCS_DEFAULT_BIN_VALUE}"
        QGC_META_VR_QGCS_DEFAULT_PROFILE="${QGC_META_VR_QGCS_SUBMODULE_DIR}/profiles/app.yaml"
    )
endif()

target_compile_definitions(ToolbarModule PRIVATE
    BYN_DRONE_DETECTOR_DEFAULT_MODEL_PATH="${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/yolov5/mujoco_drone.onnx"
    BYN_DRONE_DETECTOR_DEFAULT_LIGHTTRACK_DIR="${CMAKE_BINARY_DIR}/byn_drone_detector/model/light_track"
    ${_qgc_vr_compile_definitions}
)

if(QGC_ROM_DEBUG)
    target_compile_definitions(ToolbarModule PRIVATE ROM_DEBUG)
    if(TARGET byn_drone_detector)
        target_compile_definitions(byn_drone_detector PRIVATE ROM_DEBUG)
    endif()
    if(TARGET byn_drone_follower)
        target_compile_definitions(byn_drone_follower PRIVATE ROM_DEBUG)
    endif()
endif()

if(QGC_BYN_CSV_LOG)
    target_compile_definitions(ToolbarModule PRIVATE QGC_BYN_CSV_LOG)
endif()

if(QGC_ENABLE_VR AND LINUX AND QGC_META_VR_QGCS_APPIMAGE_SOURCE)
    set(QGC_META_VR_QGCS_BUNDLED_APPIMAGE "${CMAKE_BINARY_DIR}/meta-vr-qgcs.AppImage")
    add_custom_command(
        OUTPUT "${QGC_META_VR_QGCS_BUNDLED_APPIMAGE}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${QGC_META_VR_QGCS_APPIMAGE_SOURCE}"
            "${QGC_META_VR_QGCS_BUNDLED_APPIMAGE}"
        COMMAND chmod 0755 "${QGC_META_VR_QGCS_BUNDLED_APPIMAGE}"
        DEPENDS "${QGC_META_VR_QGCS_APPIMAGE_SOURCE}"
        COMMENT "Copying meta-vr-qgcs AppImage from submodule"
        VERBATIM
    )
    add_custom_target(QGCMetaVrQgcAppImage ALL
        DEPENDS "${QGC_META_VR_QGCS_BUNDLED_APPIMAGE}"
    )
    add_dependencies(${CMAKE_PROJECT_NAME} QGCMetaVrQgcAppImage)
    install(PROGRAMS "${QGC_META_VR_QGCS_APPIMAGE_SOURCE}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/meta_vr_qgcs"
        RENAME "meta-vr-qgcs.AppImage"
    )
endif()

if(UNIX AND NOT APPLE)
    set(BYN_DETECTOR_RUNTIME_DIR "${CMAKE_BINARY_DIR}/byn_drone_detector")
    file(MAKE_DIRECTORY
        "${BYN_DETECTOR_RUNTIME_DIR}/lib"
        "${BYN_DETECTOR_RUNTIME_DIR}/model/yolov5"
    )
    file(MAKE_DIRECTORY "${BYN_DETECTOR_RUNTIME_DIR}/model/light_track")
    file(COPY
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/light_track/lighttrack_init.onnx"
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/light_track/lighttrack_update.onnx"
        DESTINATION "${BYN_DETECTOR_RUNTIME_DIR}/model/light_track"
    )
    file(COPY
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/third_party/onnxruntime/lib/libonnxruntime.so.1.18.1"
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/third_party/rom_sdk/lib/librom_tools.so.0"
        DESTINATION "${BYN_DETECTOR_RUNTIME_DIR}/lib"
    )
    file(COPY
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/yolov5/mujoco_drone.onnx"
        DESTINATION "${BYN_DETECTOR_RUNTIME_DIR}/model/yolov5"
    )
    install(FILES
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/yolov5/mujoco_drone.onnx"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/byn_drone_detector/model/yolov5"
    )
    install(FILES
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/light_track/lighttrack_init.onnx"
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/light_track/lighttrack_update.onnx"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/byn_drone_detector/model/light_track"
    )
    if(TARGET ${CMAKE_PROJECT_NAME})
        set_property(TARGET ${CMAKE_PROJECT_NAME} APPEND PROPERTY
            BUILD_RPATH "$ORIGIN/../byn_drone_detector/lib"
        )
    endif()
endif()

target_link_libraries(ToolbarModule PRIVATE
    Qt6::Multimedia
    Qt6::Network
    Qt6::Positioning
    byn_drone_detector
    byn_drone_follower
    ${OpenCV_LIBS}
)

qt_add_resources(${CMAKE_PROJECT_NAME} toolbar_resources
    PREFIX "/res"
    BASE "${CMAKE_SOURCE_DIR}/resources"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/FlyingPaperPlane.svg"
        "${CMAKE_SOURCE_DIR}/resources/GearWithPaperPlane.svg"
        "${CMAKE_SOURCE_DIR}/resources/OpenDoor.svg"
        "${CMAKE_SOURCE_DIR}/resources/VehicleMessages.png"
)

qt_add_resources(${CMAKE_PROJECT_NAME} toolbar_qmlimages
    PREFIX "/qmlimages"
    BASE "${CMAKE_SOURCE_DIR}/src/Toolbar/Images"
    FILES
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Analyze.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Armed.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Battery.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryGreen.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryYellowGreen.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryYellow.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryOrange.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryCritical.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/BatteryEMERGENCY.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/CameraIcon.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Connect.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Disarmed.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Disconnect.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/EscIndicator.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Gears.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Gps.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/GpsAuthentication.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/GpsInterference.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Hamburger.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/HamburgerThin.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Joystick.png"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Megaphone.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/PaperPlane.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Plan.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Quad.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RC.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidEmergencyBackgroundHighlight.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidEmergencyBackground.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidFlagBackgroundGreen.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidFlagBackgroundRed.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidIconManNoID.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidIconMan.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RidIconText.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/roi.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/RTK.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal0.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal100.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal20.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal40.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal60.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Signal80.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/TelemRSSI.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/TrackingIcon.svg"
        "${CMAKE_SOURCE_DIR}/src/Toolbar/Images/Yield.svg"
)

qt_add_resources(${CMAKE_PROJECT_NAME} toolbar_gcscontrol_resources
    PREFIX "/gcscontrolIndicator"
    BASE "${CMAKE_SOURCE_DIR}/resources/gcscontrolIndicator"
    FILES
        "${CMAKE_SOURCE_DIR}/resources/gcscontrolIndicator/gcscontrol_device.svg"
        "${CMAKE_SOURCE_DIR}/resources/gcscontrolIndicator/gcscontrol_gcs.svg"
        "${CMAKE_SOURCE_DIR}/resources/gcscontrolIndicator/gcscontrol_line.svg"
)
