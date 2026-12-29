# Builds Chirami3D.dll:  cmake -S windows -B build -A x64 && cmake --build build --config Release
cmake_minimum_required(VERSION 3.24)
project(Chirami3D VERSION 1.3.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # needs no separate runtime
add_compile_options(/W4 /utf-8 /permissive- /guard:cf)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)

set(WEBVIEW2_VERSION 1.0.2903.40)
include(FetchContent)
FetchContent_Declare(webview2 URL https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${WEBVIEW2_VERSION} DOWNLOAD_NAME webview2.zip)
FetchContent_MakeAvailable(webview2)
string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" platform)

add_library(Chirami3D SHARED src/dll.cpp src/thumbnail.cpp src/preview.cpp src/model.cpp src/chirami.def src/chirami.rc)
target_compile_definitions(Chirami3D PRIVATE CHIRAMI_VERSION=${PROJECT_VERSION}
    CHIRAMI_VERSION_COMMAS=${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0)
target_include_directories(Chirami3D SYSTEM PRIVATE "${webview2_SOURCE_DIR}/build/native/include")
target_link_libraries(Chirami3D PRIVATE "${webview2_SOURCE_DIR}/build/native/${platform}/WebView2LoaderStatic.lib"
    shlwapi windowscodecs ole32 oleaut32 user32 gdi32 shell32 advapi32 version)
target_link_options(Chirami3D PRIVATE /guard:cf)
set_source_files_properties(src/model.cpp PROPERTIES COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS COMPILE_OPTIONS "/wd4996")

add_executable(chirami_test tests/host.cpp)
target_link_libraries(chirami_test PRIVATE shlwapi windowscodecs ole32 user32 gdi32 shell32 advapi32)
