cmake_minimum_required(VERSION 3.20)
project(ModelConverter CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(assimp CONFIG REQUIRED)

add_executable(ModelConverter ModelConverter.cpp)
target_link_libraries(ModelConverter PRIVATE assimp::assimp)

if(MSVC)
    target_compile_options(ModelConverter PRIVATE /W4 /utf-8)
else()
    target_compile_options(ModelConverter PRIVATE -Wall -Wextra)
endif()
