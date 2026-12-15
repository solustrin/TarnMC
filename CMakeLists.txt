cmake_minimum_required(VERSION 3.16)
project(Tarn LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(TARN_SOURCES
    src/main.cpp
    src/platform.cpp
    src/storage.cpp
    src/tunnel.cpp
    src/java.cpp
    src/loaders.cpp
    src/accounts.cpp
    src/skins.cpp
    src/minecraft.cpp
    src/modrinth.cpp
    src/servers.cpp
    third_party/miniz.c
)

if(WIN32)
    list(APPEND TARN_SOURCES icons/tarn.rc)
    add_executable(tarn WIN32 ${TARN_SOURCES})
    target_include_directories(tarn PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/include
    )
    target_compile_definitions(tarn PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(tarn PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/lib/x64/WebView2LoaderStatic.lib
        winhttp ws2_32 bcrypt comdlg32 shell32 ole32 oleaut32 dwmapi gdiplus advapi32 user32 gdi32 shlwapi version
    )
elseif(APPLE)
    add_executable(tarn MACOSX_BUNDLE ${TARN_SOURCES})
    set_target_properties(tarn PROPERTIES
        OUTPUT_NAME "Tarn"
        MACOSX_BUNDLE_BUNDLE_NAME "Tarn"
        MACOSX_BUNDLE_GUI_IDENTIFIER "dev.tarn.launcher"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "2.2.0"
        MACOSX_BUNDLE_BUNDLE_VERSION "2.2.0"
    )
    target_include_directories(tarn PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview
    )
    find_package(CURL REQUIRED)
    target_link_libraries(tarn PRIVATE
        CURL::libcurl
        "-framework Cocoa"
        "-framework CoreFoundation"
        "-framework WebKit"
        "-framework Security"
    )
else()
    add_executable(tarn ${TARN_SOURCES})
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WEBKIT REQUIRED gtk+-3.0 webkit2gtk-4.1)
    find_package(CURL REQUIRED)
    find_package(OpenSSL REQUIRED)
    target_include_directories(tarn PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview
        ${WEBKIT_INCLUDE_DIRS}
    )
    target_link_libraries(tarn PRIVATE
        ${WEBKIT_LIBRARIES}
        CURL::libcurl
        OpenSSL::Crypto
        pthread
    )
endif()
