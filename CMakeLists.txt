cmake_minimum_required(VERSION 3.14)
project(cpp-httplib-server VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# cpp-httplib (header-only HTTP server/client)
FetchContent_Declare(
  httplib
  GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
  GIT_TAG        v0.15.3
)
FetchContent_MakeAvailable(httplib)

# prometheus-cpp (core metrics only — we expose via cpp-httplib, not the built-in pull server)
set(ENABLE_TESTING    OFF CACHE BOOL "" FORCE)
set(ENABLE_PUSH       OFF CACHE BOOL "" FORCE)
set(ENABLE_PULL       OFF CACHE BOOL "" FORCE)
set(ENABLE_COMPRESSION OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  prometheus-cpp
  GIT_REPOSITORY https://github.com/jupp0r/prometheus-cpp.git
  GIT_TAG        v1.2.4
)
FetchContent_MakeAvailable(prometheus-cpp)

# nlohmann/json (header-only, used to build the OpenAPI spec)
FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG        v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

add_executable(server src/main.cpp)
target_link_libraries(server
  PRIVATE
    httplib::httplib
    prometheus-cpp::core
    nlohmann_json::nlohmann_json
)
