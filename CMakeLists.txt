cmake_minimum_required(VERSION 3.20)
project(XYZ-Web-Pick VERSION 1.0.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose build type." FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 COMPONENTS Core Gui Widgets REQUIRED)

# 1. Core Application (placed inside Release_Ready/_internal)
add_executable(XYZ-Web-Pick-Core WIN32
    src/main.cpp
    src/xyz_theme.hpp
    src/config.hpp
    src/win_integration.hpp
    resources.rc
)
set_target_properties(XYZ-Web-Pick-Core PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Release_Ready/_internal"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release_Ready/_internal"
)
target_link_libraries(XYZ-Web-Pick-Core PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets dwmapi user32 shell32 advapi32 ole32)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(XYZ-Web-Pick-Core PRIVATE -Wall $<$<CONFIG:Release>:-O3 -flto>)
    target_link_options(XYZ-Web-Pick-Core PRIVATE $<$<CONFIG:Release>:-s -flto -mwindows>)
endif()

# 2. Static Zero-Dependency Root Launcher (XYZ-Web-Pick.exe)
add_executable(XYZ-Web-Pick WIN32 src/launcher.cpp resources.rc)
set_target_properties(XYZ-Web-Pick PROPERTIES
    OUTPUT_NAME "XYZ-Web-Pick"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Release_Ready"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release_Ready"
)
target_link_libraries(XYZ-Web-Pick PRIVATE shlwapi shell32)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(XYZ-Web-Pick PRIVATE -Wall $<$<CONFIG:Release>:-O3>)
    target_link_options(XYZ-Web-Pick PRIVATE $<$<CONFIG:Release>:-s -mwindows -static -static-libgcc -static-libstdc++>)
endif()

# 2b. Short CLI Alias Launcher (xyzpick.exe) for instant terminal / Win+R PATH invocation
add_executable(xyzpick WIN32 src/launcher.cpp resources.rc)
set_target_properties(xyzpick PROPERTIES
    OUTPUT_NAME "xyzpick"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Release_Ready"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release_Ready"
)
target_link_libraries(xyzpick PRIVATE shlwapi shell32)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(xyzpick PRIVATE -Wall $<$<CONFIG:Release>:-O3>)
    target_link_options(xyzpick PRIVATE $<$<CONFIG:Release>:-s -mwindows -static -static-libgcc -static-libstdc++>)
endif()

# 3. Automated Qt Deployment & MSYS2 DLL Harvesting
find_program(WINDEPLOYQT_EXECUTABLE NAMES windeployqt windeployqt6 HINTS "${Qt6_DIR}/../../../bin")
if(WINDEPLOYQT_EXECUTABLE)
    get_filename_component(MSYS2_BIN_DIR "${WINDEPLOYQT_EXECUTABLE}" DIRECTORY)
    file(WRITE "${CMAKE_BINARY_DIR}/grab_msys2_dlls.cmake" "
        file(GLOB DLLS
            \"${MSYS2_BIN_DIR}/libstdc++-6.dll\"
            \"${MSYS2_BIN_DIR}/libgcc_s_seh-1.dll\"
            \"${MSYS2_BIN_DIR}/libwinpthread-1.dll\"
            \"${MSYS2_BIN_DIR}/libcrypto*.dll\"
            \"${MSYS2_BIN_DIR}/libssl*.dll\"
            \"${MSYS2_BIN_DIR}/libidn2-*.dll\"
            \"${MSYS2_BIN_DIR}/libunistring-*.dll\"
            \"${MSYS2_BIN_DIR}/libpcre2-*.dll\"
            \"${MSYS2_BIN_DIR}/libharfbuzz-*.dll\"
            \"${MSYS2_BIN_DIR}/libmd4c.dll\"
            \"${MSYS2_BIN_DIR}/libdouble-conversion.dll\"
            \"${MSYS2_BIN_DIR}/libbrotli*.dll\"
            \"${MSYS2_BIN_DIR}/libbz2-1.dll\"
            \"${MSYS2_BIN_DIR}/libfreetype-6.dll\"
            \"${MSYS2_BIN_DIR}/libglib-2.0-0.dll\"
            \"${MSYS2_BIN_DIR}/libgraphite2.dll\"
            \"${MSYS2_BIN_DIR}/libintl-8.dll\"
            \"${MSYS2_BIN_DIR}/libpng16-16.dll\"
            \"${MSYS2_BIN_DIR}/libzstd.dll\"
            \"${MSYS2_BIN_DIR}/zlib1.dll\"
            \"${MSYS2_BIN_DIR}/libicu*.dll\"
            \"${MSYS2_BIN_DIR}/libiconv-2.dll\"
            \"${MSYS2_BIN_DIR}/libb2-1.dll\"
        )
        file(COPY \${DLLS} DESTINATION \"\${TARGET_DIR}\")
    ")
    file(WRITE "${CMAKE_BINARY_DIR}/qt.conf" "[Paths]\nPrefix=.\nPlugins=.\nLibraries=.\nImports=qml\nQml2Imports=qml\n")

    add_custom_command(TARGET XYZ-Web-Pick-Core POST_BUILD
        COMMAND ${WINDEPLOYQT_EXECUTABLE} --no-translations --compiler-runtime --dir "${CMAKE_BINARY_DIR}/Release_Ready/_internal" "$<TARGET_FILE:XYZ-Web-Pick-Core>"
        COMMAND ${CMAKE_COMMAND} -DTARGET_DIR="$<TARGET_FILE_DIR:XYZ-Web-Pick-Core>" -P "${CMAKE_BINARY_DIR}/grab_msys2_dlls.cmake"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_BINARY_DIR}/qt.conf" "${CMAKE_BINARY_DIR}/Release_Ready/_internal/qt.conf"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/App" "${CMAKE_BINARY_DIR}/Release_Ready/_internal/App"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Data" "${CMAKE_BINARY_DIR}/Release_Ready/_internal/Data"
        COMMENT "Assembling standalone portable distribution for XYZ-Web-Pick..."
    )
endif()
