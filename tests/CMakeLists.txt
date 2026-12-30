cmake_minimum_required(VERSION 3.28...3.31)
project(obs_audio_to_websocket_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(nlohmann_json REQUIRED)

include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/tls-deps.cmake")

add_executable(ws_tls_auth_test ws_tls_auth_test.cpp ../src/websocketpp-client.cpp ../src/audio-format.cpp)
target_include_directories(ws_tls_auth_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../include")
target_compile_definitions(ws_tls_auth_test PRIVATE OBS_AUDIO_WS_STANDALONE)
target_link_libraries(ws_tls_auth_test PRIVATE nlohmann_json::nlohmann_json)
obs_audio_to_websocket_link_tls(ws_tls_auth_test)

if(UNIX AND NOT APPLE)
  target_link_libraries(ws_tls_auth_test PRIVATE pthread)
endif()
