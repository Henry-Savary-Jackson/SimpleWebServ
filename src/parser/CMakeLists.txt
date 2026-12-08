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

add_library(parser STATIC cookies.c parser.c chunked.c compression.c encoding.c qualityvalues.c mimetype.c encodingFilter.c ranged.c
    multipart.c)
target_include_directories( parser PUBLIC ../../include)
target_include_directories( parser PUBLIC ../../lib/collectc/src/include)
