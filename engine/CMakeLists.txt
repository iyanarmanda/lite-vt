cmake_minimum_required(VERSION 3.20)
project(vtuber_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs videoio objdetect face calib)
find_package(Threads REQUIRED)

add_library(vtuber_core SHARED
    src/camera_detector.cpp
    src/camera_capture.cpp
    src/face_tracker.cpp
)

target_include_directories(vtuber_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(vtuber_core
    PRIVATE
        ${OpenCV_LIBS}
        Threads::Threads
)

install(TARGETS vtuber_core LIBRARY DESTINATION lib)
