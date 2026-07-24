cmake_minimum_required(VERSION 3.25)
project(
  controls_middleware
  VERSION 0.1.0
  LANGUAGES CXX)

# Set C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Testing with Catch2
include(FetchContent)

# Fetch Catch2 from Github
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.15.2)
FetchContent_MakeAvailable(Catch2)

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
set(SCHEMA_FILES "${CMAKE_SOURCE_DIR}/schema/message.fbs")
flatbuffers_generate_headers(TARGET message_schema_headers SCHEMAS
                             ${SCHEMA_FILES})

# Compiler options
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

# Utility Library
add_library(utility)
target_sources(utility
  PUBLIC
    src/utility/logging.h
  PRIVATE
    src/utility/logging.cpp
)
target_include_directories(utility PUBLIC "${CMAKE_SOURCE_DIR}/src")

# Common Library
add_library(common)
target_sources(common
  PUBLIC
  src/common/dispatcher.h
  src/common/message.h
  src/common/message_parser.h
  src/common/unique_fd.h
  src/common/network_utils.h
  PRIVATE
  src/common/dispatcher.cpp 
  src/common/message_parser.cpp
  src/common/network_utils.cpp
)
target_include_directories(common PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(common PUBLIC flatbuffers message_schema_headers utility)

# Server Core Library
add_library(server_core)
target_sources(server_core
  PUBLIC
  src/server/server.h
  PRIVATE
  src/server/server.cpp
)
target_include_directories(server_core PUBLIC "${CMAKE_SOURCE_DIR}/src/server")
target_link_libraries(server_core PUBLIC common)

# Client Core Library
add_library(client_core src/client/client.cpp)
target_sources(client_core
  PUBLIC
  src/client/client.h
  PRIVATE
  src/client/client.cpp
)
target_include_directories(client_core PUBLIC "${CMAKE_SOURCE_DIR}/src/client")
target_link_libraries(client_core PUBLIC common)

# Server
add_executable(server src/server/main.cpp)
target_link_libraries(server PRIVATE server_core)

# Client
add_executable(client src/client/main.cpp)
target_link_libraries(client PRIVATE client_core)

# Tests
add_executable(tests)
target_sources(tests
PRIVATE
tests/helper_messages.h
tests/test_serialisation.cpp
tests/test_message_parsing.cpp
tests/test_unique_fd.cpp
tests/test_server.cpp
tests/test_client.cpp
)
target_link_libraries(tests PRIVATE 
    Catch2::Catch2WithMain
    utility
    common
    server_core
    client_core
)

# include custom targets
include(cmake/format.cmake)