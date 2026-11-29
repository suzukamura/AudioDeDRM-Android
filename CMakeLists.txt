# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.21)
project(AudioDeDRMAndroid VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets)

qt_add_executable(audiodedrm
    src/androidmain.cpp
    src/androidwindow.cpp
    src/androidwindow.h
    src/decryptworker.cpp
    src/decryptworker.h
    src/pathutils.cpp
    src/pathutils.h
    src/appicon.cpp
    src/appicon.h
    src/maskloader.cpp
    src/maskloader.h
    src/core/container.cpp
    src/core/container.h
    src/core/kgmdecryptor.cpp
    src/core/kgmdecryptor.h
    src/core/ncm/ncmdecryptor.cpp
    src/core/ncm/ncmdecryptor.h
    src/core/qmc/qmcdecryptor.cpp
    src/core/qmc/qmcdecryptor.h
    src/core/qmc/qmc_tables.h
    src/core/qishui/qishui.cpp
    src/core/qishui/qishui.h
    src/core/masktable.cpp
    src/core/masktable.h
    src/core/kgmtables.h
    third_party/tiny-aes-c/aes.c
    resources.qrc
)

target_include_directories(audiodedrm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_link_libraries(audiodedrm PRIVATE Qt6::Widgets)
target_compile_definitions(audiodedrm PRIVATE AUDIODEDRM_VERSION="${PROJECT_VERSION}")

if(ANDROID)
    set_target_properties(audiodedrm PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/packaging/android"
        QT_ANDROID_APP_NAME "AudioDeDRM"
        QT_ANDROID_PACKAGE_NAME "io.github.suzukamura.audiodedrm"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE "1"
        QT_ANDROID_COMPILE_SDK_VERSION "34"
        QT_ANDROID_TARGET_SDK_VERSION "34"
        QT_ANDROID_MIN_SDK_VERSION "23"
    )
endif()
