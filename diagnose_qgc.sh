#!/usr/bin/env bash

{
    echo "========================================"
    echo " QGroundControl Build Diagnosis"
    echo "========================================"

    echo
    echo "=== 01. SYSTEM INFORMATION ==="
    uname -a
    cmake --version
    git describe --tags --always

    echo
    echo "=== 02. BUILD CONFIGURATION ==="
    grep -E \
    'CMAKE_BUILD_TYPE:|CMAKE_GENERATOR:|CMAKE_PROJECT_NAME:|CMAKE_HOME_DIRECTORY:|CMAKE_CXX_COMPILER:|Qt6_DIR:' \
    build/CMakeCache.txt

    echo
    echo "=== 03. EXECUTABLE DISCOVERY ==="
    find build -type f -executable \
        -iname '*groundcontrol*' \
        -exec file {} \;

    echo
    echo "=== 04. EXECUTABLE SYMBOL CHECK ==="

    while IFS= read -r -d '' exe; do
        if file "$exe" | grep -q 'ELF.*executable'; then
            echo
            echo "--- Executable: $exe ---"

            file "$exe"
            stat -c 'Modified: %y | Size: %s bytes' "$exe"

            echo "--- Symbol Table ---"
            readelf -S "$exe" | grep -E 'symtab|dynsym'

            echo "--- BynCatch / Registration Symbols ---"
            nm -C --defined-only "$exe" | grep -E \
            'BynCatchController|qml_register_types_QGroundControl_Toolbar'

            echo "--- Embedded Strings ---"
            strings "$exe" | grep -E \
            'BynCatchController|qml_register_types_QGroundControl_Toolbar' \
            | head -n 30
        fi
    done < <(
        find build -type f -executable \
            -iname '*groundcontrol*' -print0
    )

    echo
    echo "=== 05. STATIC LIBRARY CHECK ==="

    while IFS= read -r -d '' lib; do
        echo
        echo "--- Library: $lib ---"

        file "$lib"
        stat -c 'Modified: %y | Size: %s bytes' "$lib"

        echo "--- Archive Members ---"
        ar t "$lib" | grep -Ei \
        'BynCatch|registration|mocs_compilation'

        echo "--- Registration Symbols ---"
        nm -C --defined-only "$lib" | grep -E \
        'qml_register_types_QGroundControl_Toolbar|BynCatchController::staticMetaObject'
    done < <(
        find build -name 'libToolbarModule.a' -print0
    )

    echo
    echo "=== 06. GENERATED REGISTRATION CODE ==="
    find build -iname '*toolbar*qmltyperegistrations.cpp' \
        -print -exec cat {} \;

    echo
    echo "=== 07. QML MODULE DEFINITION ==="
    find build -path '*/QGroundControl/Toolbar/qmldir' \
        -print -exec cat {} \;

    echo
    echo "=== 08. QML TYPE EXPORT ==="
    find build -name 'ToolbarModule.qmltypes' \
        -exec grep -n -B 5 -A 10 \
        'BynCatchController' {} \;

    echo
    echo "=== 09. QML IMPORTS ==="

    for qml in \
        src/Toolbar/FlightModeIndicator.qml \
        src/Toolbar/FlightModeMenuIndicator.qml
    do
        echo "--- $qml ---"
        grep -nE '^import|BynCatchController' "$qml"
    done

    echo
    echo "=== 10. CMAKE LINK CONFIGURATION ==="
    grep -n -C 5 'ToolbarModule' src/CMakeLists.txt

    echo
    echo "=== 11. BUILD LINKER CONFIGURATION ==="

    find build -name link.txt \
        -exec grep -l 'libToolbarModule' {} \;

    if [ -f build/build.ninja ]; then
        grep -nE 'LINK_LIBRARIES.*ToolbarModule' \
            build/build.ninja | cut -c1-2000
    fi

    echo
    echo "=== 12. APPIMAGE DISCOVERY ==="

    find . -maxdepth 5 -type f -iname '*.AppImage' \
        -exec stat -c '%n | Modified: %y | Size: %s bytes' {} \;

    echo
    echo "========================================"
    echo " DIAGNOSIS COMPLETED"
    echo "========================================"

} 2>&1 | tee qgc_diagnosis_full.txt
