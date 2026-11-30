cmake_minimum_required(VERSION 3.18)
project(MapX VERSION 0.1.0 DESCRIPTION "Smart urban route optimization for Dhaka" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(MAPX_BUILD_SERVER   "Build the REST API + web server (downloads cpp-httplib)" ON)
option(MAPX_BUILD_IMPORTER "Build the OpenStreetMap importer (downloads nlohmann/json)" ON)
option(MAPX_BUILD_TESTS    "Build the unit and integration tests" ON)
option(MAPX_BUILD_BENCH    "Build the benchmark" ON)
set(HTTPLIB_INCLUDE_DIR "" CACHE PATH "Folder containing httplib.h (skips the download)")
set(NLOHMANN_JSON_INCLUDE_DIR "" CACHE PATH "Folder containing json.hpp or nlohmann/json.hpp (skips the download)")

function(mapx_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

# ---------------------------------------------------------------- core library (std only)
add_library(mapx_core STATIC
  backend/core/models/types.cpp
  backend/core/geographic/geo.cpp
  backend/core/graph/graph.cpp
  backend/core/graph/graph_io.cpp
  backend/core/graph/sample_graph.cpp
  backend/core/utils/kv_config.cpp
  backend/core/algorithms/shortest_path.cpp
  backend/core/traffic/traffic.cpp
  backend/core/routing/gazetteer.cpp
  backend/core/routing/route_service.cpp)
target_include_directories(mapx_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/backend/core)
mapx_warnings(mapx_core)

# ---------------------------------------------------------------- HTTP-independent API handlers
add_library(mapx_api STATIC backend/server/api/handlers.cpp)
target_include_directories(mapx_api PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/backend/server)
target_link_libraries(mapx_api PUBLIC mapx_core)
mapx_warnings(mapx_api)

# ---------------------------------------------------------------- importer logic (std only) and graph generators
add_library(mapx_importer_lib STATIC backend/importer/graph_builder.cpp)
target_include_directories(mapx_importer_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/backend)
target_link_libraries(mapx_importer_lib PUBLIC mapx_core)
mapx_warnings(mapx_importer_lib)

add_library(mapx_graphgen STATIC experiments/generate_graphs.cpp)
target_include_directories(mapx_graphgen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/experiments)
target_link_libraries(mapx_graphgen PUBLIC mapx_core)
mapx_warnings(mapx_graphgen)

add_executable(mapx_gen_sample backend/importer/gen_sample.cpp)
target_link_libraries(mapx_gen_sample PRIVATE mapx_core)

include(FetchContent)

# ---------------------------------------------------------------- web server (cpp-httplib, header only)
if(MAPX_BUILD_SERVER)
  if(HTTPLIB_INCLUDE_DIR)
    set(MAPX_HTTPLIB_DIR ${HTTPLIB_INCLUDE_DIR})
  else()
    FetchContent_Declare(httplib
      URL https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.16.1/httplib.h
      DOWNLOAD_NO_EXTRACT TRUE)
    FetchContent_MakeAvailable(httplib)
    set(MAPX_HTTPLIB_DIR ${httplib_SOURCE_DIR})
  endif()
  find_package(Threads REQUIRED)
  add_executable(mapx_server backend/server/main.cpp)
  target_include_directories(mapx_server PRIVATE ${MAPX_HTTPLIB_DIR})
  target_link_libraries(mapx_server PRIVATE mapx_api mapx_core Threads::Threads)
  if(WIN32)
    target_compile_definitions(mapx_server PRIVATE NOMINMAX _WIN32_WINNT=0x0A00)
    target_link_libraries(mapx_server PRIVATE ws2_32)
  endif()
  mapx_warnings(mapx_server)
endif()

# ---------------------------------------------------------------- OSM importer (nlohmann/json, header only)
if(MAPX_BUILD_IMPORTER)
  if(NLOHMANN_JSON_INCLUDE_DIR)
    set(MAPX_JSON_DIR ${NLOHMANN_JSON_INCLUDE_DIR})
  else()
    FetchContent_Declare(nlohmann_json
      URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp
      DOWNLOAD_NO_EXTRACT TRUE)
    FetchContent_MakeAvailable(nlohmann_json)
    set(MAPX_JSON_DIR ${nlohmann_json_SOURCE_DIR})
  endif()
  add_executable(mapx_import backend/importer/main.cpp backend/importer/overpass_json.cpp)
  target_include_directories(mapx_import PRIVATE ${MAPX_JSON_DIR})
  target_link_libraries(mapx_import PRIVATE mapx_importer_lib mapx_core)
  mapx_warnings(mapx_import)
endif()

# ---------------------------------------------------------------- tests and benchmark
if(MAPX_BUILD_TESTS)
  enable_testing()
  add_executable(mapx_tests
    tests/test_main.cpp tests/test_config.cpp tests/test_graph.cpp tests/test_algorithms.cpp tests/test_traffic.cpp
    tests/test_spatial.cpp tests/test_routing.cpp tests/test_importer.cpp tests/test_api.cpp)
  target_include_directories(mapx_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  target_link_libraries(mapx_tests PRIVATE mapx_api mapx_importer_lib mapx_graphgen mapx_core)
  mapx_warnings(mapx_tests)
  add_test(NAME mapx_tests COMMAND mapx_tests WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
endif()

if(MAPX_BUILD_BENCH)
  add_executable(mapx_bench experiments/benchmark.cpp)
  target_link_libraries(mapx_bench PRIVATE mapx_graphgen mapx_core)
  mapx_warnings(mapx_bench)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  add_custom_target(run_bench
    COMMAND mapx_bench
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running benchmarks (writes results/performance.csv)")
  if(Python3_FOUND)
    add_custom_target(plots
      COMMAND ${Python3_EXECUTABLE} experiments/plot_results.py
      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
      COMMENT "Plotting results/performance.csv")
  endif()
endif()
