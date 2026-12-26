cmake_minimum_required(VERSION 3.24)
project(studio-ai-filters VERSION 0.3.0 LANGUAGES CXX)

if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "studio-ai-filters builds on Windows and Linux.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Populated by scripts/fetch-deps.ps1 (Windows) or scripts/linux/fetch-deps.sh
if(WIN32)
  set(DEFAULT_DEPS_DIR "${CMAKE_SOURCE_DIR}/deps")
else()
  set(DEFAULT_DEPS_DIR "${CMAKE_SOURCE_DIR}/deps/linux")
endif()
set(DEPS_DIR "${DEFAULT_DEPS_DIR}" CACHE PATH "Folder holding ONNX Runtime, the models and, on Windows, libobs")

set(required_files "${DEPS_DIR}/onnxruntime/include/onnxruntime_cxx_api.h")
if(WIN32)
  list(APPEND required_files
    "${DEPS_DIR}/obs-studio/libobs/obs-module.h"
    "${DEPS_DIR}/obs-lib/obs.lib"
    "${DEPS_DIR}/onnxruntime/lib/onnxruntime.lib")
else()
  list(APPEND required_files "${DEPS_DIR}/onnxruntime/lib/libonnxruntime.so.1")
endif()
foreach(required IN LISTS required_files)
  if(NOT EXISTS "${required}")
    message(FATAL_ERROR "Missing ${required}. Run the fetch-deps script first.")
  endif()
endforeach()

add_library(studio-ai-filters MODULE
  src/plugin-main.cpp
  src/background-filter.cpp
  src/inference-worker.cpp
  src/inference-worker.h
  src/onnx-segmenter.cpp
  src/ort-path.h
  src/segmenter.h
  src/speech-enhancer.cpp
  src/speech-enhancer.h
  src/studio-audio-filter.cpp
  src/voice-chain.h)

target_include_directories(studio-ai-filters PRIVATE "${DEPS_DIR}/onnxruntime/include")
target_compile_definitions(studio-ai-filters PRIVATE PLUGIN_VERSION="${PROJECT_VERSION}")

# Staged layout: dist/studio-ai-filters/{bin/64bit,data}, or dist/linux/... on Linux
if(WIN32)
  set(STAGE "${CMAKE_SOURCE_DIR}/dist/studio-ai-filters")

  target_sources(studio-ai-filters PRIVATE src/http-segmenter.cpp)
  target_include_directories(studio-ai-filters PRIVATE
    "${DEPS_DIR}/obs-studio/libobs"
    "${DEPS_DIR}/generated")
  target_link_libraries(studio-ai-filters PRIVATE
    "${DEPS_DIR}/obs-lib/obs.lib"
    "${DEPS_DIR}/onnxruntime/lib/onnxruntime.lib"
    winhttp windowscodecs shlwapi ole32 oleaut32)
  target_compile_definitions(studio-ai-filters PRIVATE
    UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_compile_options(studio-ai-filters PRIVATE /utf-8 /W3 /EHsc /permissive-)

  install(FILES
    "${DEPS_DIR}/onnxruntime/bin/onnxruntime.dll"
    "${DEPS_DIR}/directml/bin/DirectML.dll"
    DESTINATION "${STAGE}/bin/64bit")
else()
  set(STAGE "${CMAKE_SOURCE_DIR}/dist/linux/studio-ai-filters")

  find_package(libobs REQUIRED)
  find_package(Threads REQUIRED)

  target_sources(studio-ai-filters PRIVATE src/http-segmenter-stub.cpp)
  target_link_libraries(studio-ai-filters PRIVATE
    OBS::libobs
    "${DEPS_DIR}/onnxruntime/lib/libonnxruntime.so.1"
    Threads::Threads)
  target_compile_options(studio-ai-filters PRIVATE -Wall -Wextra -fvisibility=hidden)
  # ONNX Runtime ships next to the plugin.
  set_target_properties(studio-ai-filters PROPERTIES
    PREFIX ""
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN")

  # The .so.1 name is a symlink in the download; ship the real file under it.
  file(REAL_PATH "${DEPS_DIR}/onnxruntime/lib/libonnxruntime.so.1" ORT_LIBRARY)
  install(FILES "${ORT_LIBRARY}" DESTINATION "${STAGE}/bin/64bit" RENAME libonnxruntime.so.1)
endif()

install(TARGETS studio-ai-filters LIBRARY DESTINATION "${STAGE}/bin/64bit")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/data/" DESTINATION "${STAGE}/data")
install(DIRECTORY "${DEPS_DIR}/models/" DESTINATION "${STAGE}/data/models" OPTIONAL)
install(DIRECTORY "${DEPS_DIR}/models-audio/" DESTINATION "${STAGE}/data/audio-models" OPTIONAL)

option(BUILD_SMOKE_TEST "Build the test that runs both filters in libobs (Linux)" OFF)
if(BUILD_SMOKE_TEST AND NOT WIN32)
  find_package(X11 REQUIRED)
  find_path(OBS_MODULE_PREFIX obs-plugins/image-source.so
    PATHS /usr/lib /usr/local/lib PATH_SUFFIXES "${CMAKE_LIBRARY_ARCHITECTURE}" REQUIRED)
  find_path(OBS_DATA_PREFIX obs-plugins/image-source PATHS /usr/share/obs /usr/local/share/obs REQUIRED)
  add_executable(obs-smoke-test tests/obs-smoke-test.cpp)
  target_link_libraries(obs-smoke-test PRIVATE OBS::libobs X11::X11)
  target_compile_definitions(obs-smoke-test PRIVATE
    OBS_PLUGIN_DIR="${OBS_MODULE_PREFIX}/obs-plugins"
    OBS_PLUGIN_DATA_DIR="${OBS_DATA_PREFIX}/obs-plugins")
endif()
