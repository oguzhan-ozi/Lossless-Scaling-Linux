cmake_minimum_required(VERSION 3.22)
project(lossless-scaling-linux VERSION 1.5.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT Vulkan_INCLUDE_DIR AND NOT EXISTS "/usr/include/vulkan/vulkan.h" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan-headers/vulkan/vulkan.h")
    set(Vulkan_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vulkan-headers" CACHE PATH "Local Vulkan Headers" FORCE)
endif()
find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)
find_package(Vulkan REQUIRED)
find_package(PkgConfig REQUIRED)

pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(EVDEV REQUIRED IMPORTED_TARGET libevdev)
pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11 xext xfixes xrandr)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)

find_program(GLSLC_EXECUTABLE glslc REQUIRED)

# Compile GLSL shaders to SPIR-V
set(SHADER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(SHADER_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_BIN_DIR}")

set(SHADER_SOURCES
    "${SHADER_SRC_DIR}/scaler.comp"
    "${SHADER_SRC_DIR}/sharpen.comp"
    "${SHADER_SRC_DIR}/present.vert"
    "${SHADER_SRC_DIR}/present.frag"
)

set(SHADER_SPVS)
foreach(SHADER ${SHADER_SOURCES})
    get_filename_component(FNAME "${SHADER}" NAME)
    set(SPV "${SHADER_BIN_DIR}/${FNAME}.spv")
    add_custom_command(
        OUTPUT "${SPV}"
        COMMAND "${GLSLC_EXECUTABLE}" -O --target-env=vulkan1.2 "${SHADER}" -o "${SPV}"
        DEPENDS "${SHADER}"
        COMMENT "Compiling GLSL shader ${FNAME}"
        VERBATIM
    )
    list(APPEND SHADER_SPVS "${SPV}")
endforeach()
add_custom_target(compile_shaders DEPENDS ${SHADER_SPVS})

# Generate shaders.qrc inside binary dir so all .spv files are embedded
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/shaders.qrc"
"<RCC>\n  <qresource prefix=\"/shaders\">\n"
"    <file alias=\"scaler.comp.spv\">${SHADER_BIN_DIR}/scaler.comp.spv</file>\n"
"    <file alias=\"sharpen.comp.spv\">${SHADER_BIN_DIR}/sharpen.comp.spv</file>\n"
"    <file alias=\"present.vert.spv\">${SHADER_BIN_DIR}/present.vert.spv</file>\n"
"    <file alias=\"present.frag.spv\">${SHADER_BIN_DIR}/present.frag.spv</file>\n"
"  </qresource>\n</RCC>\n"
)

set(SOURCES
    src/main.cpp
    src/core/config.cpp
    src/core/i18n.cpp
    src/core/dll_loader.cpp
    src/core/gnome_helper.cpp
    src/engine/vulkan_context.cpp
    src/engine/lsfg3_pipeline.cpp
    src/engine/scaler_pipeline.cpp
    src/engine/overlay_window.cpp
    src/engine/scaling_session.cpp
    src/capture/session_closed_relay.hpp
    src/capture/window_locator.cpp
    src/capture/window_tracker.cpp
    src/capture/mutter_screencast.cpp
    src/capture/portal_screencast.cpp
    src/capture/x11_capture.cpp
    src/capture/display_info.cpp
    src/input/global_hotkey.cpp
    src/input/cursor_controller.cpp
    src/ui/fluent_widgets.cpp
    src/ui/fluent_theme.cpp
    src/ui/profile_page.cpp
    src/ui/profile_dialog.cpp
    src/ui/manual_page.cpp
    src/ui/settings_page.cpp
    src/ui/main_window.cpp
    resources/resources.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/shaders.qrc"
)

add_executable(${PROJECT_NAME} ${SOURCES})
add_dependencies(${PROJECT_NAME} compile_shaders)

target_include_directories(${PROJECT_NAME} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    APP_VERSION="${PROJECT_VERSION}"
    DEFAULT_DLL_SEARCH_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../Lossless Scaling"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::DBus
    Qt6::Network
    Vulkan::Vulkan
    PkgConfig::PIPEWIRE
    PkgConfig::EVDEV
    PkgConfig::X11
    PkgConfig::WAYLAND
    pthread
)

target_compile_options(${PROJECT_NAME} PRIVATE
    -Wall -Wextra -Wno-unused-parameter
)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin)
install(FILES data/lossless-scaling-linux.desktop DESTINATION share/applications)
install(FILES data/icons/256x256/apps/lossless-scaling-linux.png
        DESTINATION share/icons/hicolor/256x256/apps)
install(FILES data/icons/scalable/apps/lossless-scaling-linux.svg
        DESTINATION share/icons/hicolor/scalable/apps)
install(FILES shaders/LICENSES.md DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/lossless-scaling-linux)
install(FILES data/io.github.oguzhan_ozi.LosslessScalingLinux.metainfo.xml
        DESTINATION share/metainfo)

# CPack configuration for .deb and .rpm packages
set(CPACK_PACKAGE_NAME "lossless-scaling-linux")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Oğuzhan Arslan")
set(CPACK_PACKAGE_CONTACT "Oğuzhan Arslan <oguzhan.arsln3461@tutamail.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/oguzhan-ozi/Lossless-Scaling-Linux")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native Linux Vulkan Frame Generation (LSFG 3.1) and Upscaling")
set(CPACK_PACKAGE_DESCRIPTION "Native C++20 / Qt6 / Vulkan Linux client for Lossless Scaling with LSFG 3.1 frame generation, zero-picker scaling, Ctrl+Alt+S global hotkey, preset profiles, and 9 languages.")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_STRIP_FILES ON)

# Versions restarted at 1.5.0 after 3.2.2; the epoch lets package managers treat 1.5.0 as the newer one
set(CPACK_DEBIAN_PACKAGE_EPOCH 1)
set(CPACK_RPM_PACKAGE_EPOCH 1)

# DEB
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
set(CPACK_DEBIAN_PACKAGE_SECTION "games")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME "${CPACK_PACKAGE_NAME}_${PROJECT_VERSION}_amd64.deb") # DEB-DEFAULT would include the epoch

# RPM
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Amusements/Games")
set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications
    /usr/share/icons
    /usr/share/icons/hicolor
    /usr/share/icons/hicolor/256x256
    /usr/share/icons/hicolor/256x256/apps
    /usr/share/icons/hicolor/scalable
    /usr/share/icons/hicolor/scalable/apps
    /usr/share/metainfo
)

include(CPack)
