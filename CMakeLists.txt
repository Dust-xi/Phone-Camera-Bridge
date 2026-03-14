cmake_minimum_required(VERSION 3.15)
project(PhoneCameraBridge VERSION 1.0.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

find_path(FFMPEG_INCLUDE_DIR
    NAMES libavcodec/avcodec.h
    PATHS $ENV{FFMPEG_PATH}/include
    DOC "FFmpeg include directory"
)

find_library(FFMPEG_AVCODEC
    NAMES avcodec
    PATHS $ENV{FFMPEG_PATH}/lib
    DOC "FFmpeg avcodec library"
)

find_library(FFMPEG_AVFORMAT
    NAMES avformat
    PATHS $ENV{FFMPEG_PATH}/lib
    DOC "FFmpeg avformat library"
)

find_library(FFMPEG_AVUTIL
    NAMES avutil
    PATHS $ENV{FFMPEG_PATH}/lib
    DOC "FFmpeg avutil library"
)

find_library(FFMPEG_SWSCALE
    NAMES swscale
    PATHS $ENV{FFMPEG_PATH}/lib
    DOC "FFmpeg swscale library"
)

set(FFMPEG_LIBRARIES
    ${FFMPEG_AVCODEC}
    ${FFMPEG_AVFORMAT}
    ${FFMPEG_AVUTIL}
    ${FFMPEG_SWSCALE}
)

if(FFMPEG_INCLUDE_DIR AND FFMPEG_LIBRARIES)
    message(STATUS "Found FFmpeg: ${FFMPEG_INCLUDE_DIR}")
    set(FFMPEG_FOUND TRUE)
else()
    message(WARNING "FFmpeg not found. Video decoding will be limited.")
    set(FFMPEG_FOUND FALSE)
endif()

add_executable(phone_camera_bridge
    src/main.cpp
    src/network/stream_receiver.cpp
    src/video/video_decoder.cpp
    src/video/frame_buffer.cpp
    src/virtual_camera/virtual_camera_base.cpp
)

target_include_directories(phone_camera_bridge PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${FFMPEG_INCLUDE_DIR}
)

target_link_libraries(phone_camera_bridge PRIVATE
    Threads::Threads
    ws2_32
)

if(FFMPEG_FOUND)
    target_link_libraries(phone_camera_bridge PRIVATE ${FFMPEG_LIBRARIES})
    target_compile_definitions(phone_camera_bridge PRIVATE FFMPEG_AVAILABLE)
endif()

if(WIN32)
    target_compile_definitions(phone_camera_bridge PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
endif()

# ============================================================================
# DirectShow 虚拟摄像头 DLL (仅 Windows)
# ============================================================================
if(WIN32)
    option(BUILD_DIRECTSHOW_FILTER "Build DirectShow virtual camera filter" ON)
    
    if(BUILD_DIRECTSHOW_FILTER)
        add_library(phone_camera_filter SHARED
            src/virtual_camera/directshow_source_filter.cpp
            src/virtual_camera/dll_export.cpp
            src/video/frame_buffer.cpp
        )
        
        target_include_directories(phone_camera_filter PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
        )
        
        target_compile_definitions(phone_camera_filter PRIVATE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
            UNICODE
            _UNICODE
        )
        
        target_link_libraries(phone_camera_filter PRIVATE
            Threads::Threads
            strmiids
            ole32
            oleaut32
            uuid
            user32
            advapi32
        )
        
        set_target_properties(phone_camera_filter PROPERTIES
            OUTPUT_NAME "phone_camera_filter"
            PREFIX ""
            SUFFIX ".ax"
        )
        
        if(MSVC)
            target_compile_options(phone_camera_filter PRIVATE
                /EHsc
            )
        endif()
        
        message(STATUS "DirectShow virtual camera filter will be built")
    endif()
endif()

option(BUILD_TESTS "Build test programs" OFF)
if(BUILD_TESTS)
    add_subdirectory(tests)
endif()
