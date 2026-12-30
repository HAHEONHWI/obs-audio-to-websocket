cmake_minimum_required(VERSION 3.28...3.31)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

# Enable C++17 for all platforms
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Find OBS and dependencies
find_package(libobs REQUIRED)
find_package(obs-frontend-api REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

# Find dependencies
find_package(nlohmann_json REQUIRED)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/tls-deps.cmake")

# Plugin files
set(
  plugin_SOURCES
  src/plugin-main.cpp
  src/audio-streamer.cpp
  src/websocketpp-client.cpp
  src/settings-dialog.cpp
  src/audio-format.cpp
)

set(
  plugin_HEADERS
  include/obs-audio-to-websocket/audio-streamer.hpp
  include/obs-audio-to-websocket/websocketpp-client.hpp
  include/obs-audio-to-websocket/settings-dialog.hpp
  include/obs-audio-to-websocket/audio-format.hpp
  include/obs-audio-to-websocket/obs-source-wrapper.hpp
  include/obs-audio-to-websocket/constants.hpp
  include/obs-audio-to-websocket/ws-log.hpp
)

# UI files (currently none - UI is created programmatically)
# set(plugin_UI)

# Add plugin
add_library(${CMAKE_PROJECT_NAME} MODULE ${plugin_SOURCES} ${plugin_HEADERS})

# Plugin includes
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Link libraries
target_link_libraries(
  ${CMAKE_PROJECT_NAME}
  PRIVATE OBS::libobs OBS::obs-frontend-api Qt6::Core Qt6::Widgets nlohmann_json::nlohmann_json
)
obs_audio_to_websocket_link_tls(${CMAKE_PROJECT_NAME})

# Platform-specific settings
if(OS_LINUX)
  target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE -fpermissive -Wno-error=format-overflow)
elseif(OS_MACOS)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE -Wno-error=missing-declarations -Wno-error=deprecated-declarations
  )
elseif(OS_WINDOWS)
  target_compile_definitions(
    ${CMAKE_PROJECT_NAME}
    PRIVATE _WIN32_WINNT=0x0603 _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN NOMINMAX
  )
  # Ensure MSVC properly detects C++ mode
  target_compile_options(${CMAKE_PROJECT_NAME} PRIVATE /Zc:__cplusplus)
endif()

# Windows specific
if(OS_WINDOWS)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32 mswsock)

  if(NOT DEFINED OBS_RUNTIME_DIR)
    set(OBS_RUNTIME_DIR "${OBS_DIR}/bin/64bit")
  endif()

  set(OBS_LIBRARY_DESTINATION "${OBS_RUNTIME_DIR}")
  set(OBS_PLUGIN_DESTINATION "obs-plugins/64bit")
endif()

# macOS specific
if(OS_MACOS)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++")
endif()

# Linux specific
if(OS_LINUX)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE pthread)
endif()

# Set Qt properties
set_target_properties(
  ${CMAKE_PROJECT_NAME}
  PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
)

# UI search path
set(CMAKE_AUTOUIC_SEARCH_PATHS ${CMAKE_CURRENT_SOURCE_DIR}/ui)

# Plugin configuration
set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${CMAKE_PROJECT_NAME})

# Install locale files
install(DIRECTORY data/locale DESTINATION data/obs-plugins/${CMAKE_PROJECT_NAME} FILES_MATCHING PATTERN "*.ini")
