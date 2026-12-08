cmake_minimum_required(VERSION 3.23)

# set the project name and version
project(MyWebServer VERSION 0.1 LANGUAGES C)


set(CMAKE_C_STANDARD 23)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_C_STANDARD_REQUIRED OFF)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED OFF)
set(CMAKE_CXX_EXTENSIONS ON)


set(CMAKE_BUILD_TYPE Debug)

add_library(auth STATIC auth.c authfilter.c authhandler.c csrf.c cors.c )
target_include_directories( auth PUBLIC ../../include)
target_include_directories( auth  PUBLIC ../../lib/collectc/src/include)
