# The wanderyn GDExtension: Wanderyn's shared native code (native/src) for the Godot game, built
# into addons/wanderyn/bin as libwanderyn.<platform>.<template>.<arch>. godot-cpp is hop-godot's
# (extern/hop-godot/extern/godot-cpp), so both extensions are built against the same Godot API.
cmake_minimum_required(VERSION 3.22)
project(wanderyn-native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(GODOT_CPP_DIR "${ROOT}/extern/hop-godot/extern/godot-cpp" CACHE PATH "godot-cpp's source")
if(NOT EXISTS "${GODOT_CPP_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "godot-cpp is missing: git submodule update --init --recursive extern/hop-godot")
endif()
add_subdirectory("${GODOT_CPP_DIR}" godot-cpp)

add_library(wanderyn SHARED register_types.cpp wanderyn_story.cpp)
target_include_directories(wanderyn PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${ROOT}/native/src")
target_link_libraries(wanderyn PRIVATE godot::cpp)

string(TOLOWER "${CMAKE_SYSTEM_NAME}" SYSTEM_NAME)
if(SYSTEM_NAME STREQUAL "darwin")
    set(SYSTEM_NAME "macos")
endif()
if(WANDERYN_PLATFORM_NAME)
    set(SYSTEM_NAME "${WANDERYN_PLATFORM_NAME}")
endif()
string(TOLOWER "${CMAKE_BUILD_TYPE}" BUILD_TYPE)
if(BUILD_TYPE STREQUAL "debug" OR BUILD_TYPE STREQUAL "relwithdebinfo" OR BUILD_TYPE STREQUAL "")
    set(GODOT_BUILD_TYPE "template_debug")
else()
    set(GODOT_BUILD_TYPE "template_release")
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    set(ARCH "arm64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(ARCH "x86_64")
else()
    set(ARCH "${CMAKE_SYSTEM_PROCESSOR}")
endif()

set_target_properties(wanderyn PROPERTIES
    OUTPUT_NAME "wanderyn.${SYSTEM_NAME}.${GODOT_BUILD_TYPE}.${ARCH}"
    PREFIX "lib"
    LIBRARY_OUTPUT_DIRECTORY "${ROOT}/addons/wanderyn/bin"
    RUNTIME_OUTPUT_DIRECTORY "${ROOT}/addons/wanderyn/bin"
)
