cmake_minimum_required(VERSION 3.16)
project(cv_hw1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 找 OpenCV：找不到时用 -DOpenCV_DIR=<opencv>/build 指定，例如 -DOpenCV_DIR=D:/opencv/build
find_package(OpenCV QUIET)

# 新版 VS（如 VS2026）的 MSVC_VERSION 不被旧版 OpenCVConfig.cmake 认识，
# 会找不到 x64/vc16 目录；这里强制指定二进制兼容的 vc16 运行时再找一次
if(NOT OpenCV_FOUND AND MSVC)
    set(OpenCV_RUNTIME vc16 CACHE STRING "" FORCE)
    set(OpenCV_ARCH x64 CACHE STRING "" FORCE)
    find_package(OpenCV QUIET)
endif()

if(NOT OpenCV_FOUND)
    message(FATAL_ERROR "未找到 OpenCV，请配置时加 -DOpenCV_DIR=<OpenCV>/build")
endif()

message(STATUS "OpenCV ${OpenCV_VERSION}: ${OpenCV_INCLUDE_DIRS}")

add_executable(cv_hw1 src/main.cpp)
target_include_directories(cv_hw1 PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(cv_hw1 PRIVATE ${OpenCV_LIBS})

if(MSVC)
    target_compile_options(cv_hw1 PRIVATE /utf-8)   # 源码含中文，按 UTF-8 解析
endif()

# 运行/调试时把工作目录设为源码目录，保证能按相对路径找到 images/
set_target_properties(cv_hw1 PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
