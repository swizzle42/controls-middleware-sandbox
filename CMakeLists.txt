cmake_minimum_required(VERSION 3.25)
project(
  controls_middleware
  VERSION 0.1.0
  LANGUAGES CXX)

# Set C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler options
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# External Libraries flatbuffers
set(FLATBUFFERS_BUILD_TESTS
    OFF
    CACHE INTERNAL "")
set(FLATBUFFERS_BUILD_FLATC
    ON
    CACHE INTERNAL "")

set(FLATBUFFERS_SRC_DIR "${CMAKE_SOURCE_DIR}/flatbuffers")
add_subdirectory(${FLATBUFFERS_SRC_DIR}
                 ${CMAKE_CURRENT_BINARY_DIR}/flatbuffers-build EXCLUDE_FROM_ALL)

# Flatbuffers Schema Generation
include(${FLATBUFFERS_SRC_DIR}/CMake/BuildFlatBuffers.cmake)
set(SCHEMA_FILES "${CMAKE_SOURCE_DIR}/schema/telemetry.fbs")
flatbuffers_generate_headers(TARGET message_schema_headers SCHEMAS
                             ${SCHEMA_FILES})

# Common Library
add_library(controls_common src/common/logging.cpp src/common/dispatcher.cpp)
target_link_libraries(controls_common PUBLIC flatbuffers
                                              message_schema_headers)
target_include_directories(controls_common PUBLIC "${CMAKE_SOURCE_DIR}/include")

# Server Core Library
add_library(server_core src/server/server.cpp)
target_include_directories(server_core PUBLIC "${CMAKE_SOURCE_DIR}/src/server")
target_link_libraries(server_core PUBLIC
  controls_common
)

# Broker Server Executable
add_executable(broker_server src/server/main.cpp)
target_link_libraries(broker_server PRIVATE server_core)

# Client Core Library
add_library(client_core src/client/client.cpp)
target_include_directories(client_core PUBLIC "${CMAKE_SOURCE_DIR}/src/client")
target_link_libraries(client_core PUBLIC
  controls_common
)

# Sensor Client Executable
add_executable(sensor_client src/client/main.cpp)
target_link_libraries(sensor_client PRIVATE client_core)

# include custom targets
include(cmake/format.cmake)

# Testing with Catch2
include(FetchContent)

# Fetch Catch2 from Github
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.15.2)
FetchContent_MakeAvailable(Catch2)

# Enable CTest integration
include(CTest)

# Create the test executable
add_executable(broker_tests tests/test_serialisation.cpp tests/test_server_frame_extraction.cpp)
target_link_libraries(broker_tests PRIVATE 
    Catch2::Catch2WithMain
    controls_common
    server_core
)

add_test(NAME BrokerTests COMMAND broker_tests)