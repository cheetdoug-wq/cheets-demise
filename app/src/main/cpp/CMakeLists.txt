# Cheet's Demise — native build for Android (Quest 3, arm64-v8a)
cmake_minimum_required(VERSION 3.22.1)
project(cheetsdemise CXX C)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_LIST_DIR}/game_sources.cmake)

find_package(OpenXR REQUIRED CONFIG)   # prefab from org.khronos.openxr:openxr_loader_for_android

add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)

add_library(cheetsdemise SHARED ${CD_GAME_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/android_main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/android_media.cpp)
target_include_directories(cheetsdemise PRIVATE ${CD_GAME_DIR} ${CD_ROOT}/third_party/stb ${CD_ROOT}/third_party/JoltPhysics)
target_compile_options(cheetsdemise PRIVATE -O2 -Wall -Wno-unused-function -Wno-unused-variable -Wno-missing-braces)
# NativeActivity looks up ANativeActivity_onCreate; keep it exported
set_target_properties(cheetsdemise PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
target_link_libraries(cheetsdemise PRIVATE native_app_glue Jolt OpenXR::openxr_loader
    android log EGL GLESv3 aaudio mediandk nativewindow)
