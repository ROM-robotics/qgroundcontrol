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
    SOURCES
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchController.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchController.cc
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchStatus.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynCatchStatus.cc
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynDroneDetector.h
        ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch/BynDroneDetector.cc
    NO_PLUGIN
)

find_package(OpenCV REQUIRED)

set(BYN_DRONE_DETECTOR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(
    "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector"
    "${CMAKE_BINARY_DIR}/byn_drone_detector"
)

target_include_directories(ToolbarModule PRIVATE
    ${CMAKE_SOURCE_DIR}/myanmar_developer/byn_catch
    ${OpenCV_INCLUDE_DIRS}
)

target_compile_definitions(ToolbarModule PRIVATE
    BYN_DRONE_DETECTOR_DEFAULT_MODEL_PATH="${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/yolov5/drone_v1200.onnx"
)

if(UNIX AND NOT APPLE)
    set(BYN_DETECTOR_RUNTIME_DIR "${CMAKE_BINARY_DIR}/byn_drone_detector")
    file(MAKE_DIRECTORY
        "${BYN_DETECTOR_RUNTIME_DIR}/lib"
        "${BYN_DETECTOR_RUNTIME_DIR}/model/yolov5"
    )
    file(COPY
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/third_party/onnxruntime/lib/libonnxruntime.so.1.18.1"
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/third_party/rom_sdk/lib/librom_tools.so.0"
        DESTINATION "${BYN_DETECTOR_RUNTIME_DIR}/lib"
    )
    file(COPY
        "${CMAKE_SOURCE_DIR}/myanmar_developer/byn_drone_detector/model/yolov5/drone_v1200.onnx"
        DESTINATION "${BYN_DETECTOR_RUNTIME_DIR}/model/yolov5"
    )
    if(TARGET ${CMAKE_PROJECT_NAME})
        set_property(TARGET ${CMAKE_PROJECT_NAME} APPEND PROPERTY
            BUILD_RPATH "$ORIGIN/../byn_drone_detector/lib"
        )
    endif()
endif()

target_link_libraries(ToolbarModule PRIVATE
    Qt6::Multimedia
    Qt6::Positioning
    byn_drone_detector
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
