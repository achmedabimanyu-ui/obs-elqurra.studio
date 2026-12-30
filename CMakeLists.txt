cmake_minimum_required(VERSION 3.22)
project(el-qurra-studio VERSION 1.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

add_library(${PROJECT_NAME} MODULE
  src/plugin-main.cpp
  src/control-dock.cpp src/control-dock.hpp
  src/hdmi-router.cpp src/hdmi-router.hpp
  src/iso-recorder.cpp src/iso-recorder.hpp
  src/guide-audio.cpp src/guide-audio.hpp
  src/voice-filter.cpp src/voice-filter.hpp src/voice-fx.hpp
  src/preset-store.cpp src/preset-store.hpp
  src/studio-window.cpp src/studio-window.hpp src/knob.cpp src/knob.hpp
  src/auto-switch.cpp src/auto-switch.hpp src/talk-switch.hpp
  src/config-manager.cpp src/config-manager.hpp)
target_compile_definitions(${PROJECT_NAME} PRIVATE PLUGIN_VERSION="${PROJECT_VERSION}")
target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
set_target_properties(${PROJECT_NAME} PROPERTIES PREFIX "")

if(WIN32)
  # Header dari source OBS, import library dibuat dari DLL OBS yang terpasang,
  # jadi OBS sendiri tidak perlu di-build.
  set(OBS_SOURCE_DIR "" CACHE PATH "Folder source code OBS (versi sama dengan OBS terpasang)")
  set(OBS_INSTALL_DIR "C:/Program Files/obs-studio" CACHE PATH "Folder OBS terpasang")
  get_filename_component(MSVC_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
  foreach(lib obs obs-frontend-api)
    set(def "${CMAKE_BINARY_DIR}/${lib}.def")
    execute_process(COMMAND "${MSVC_BIN}/dumpbin.exe" /nologo /exports "${OBS_INSTALL_DIR}/bin/64bit/${lib}.dll"
      OUTPUT_VARIABLE exports COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "\n +[0-9]+ +[0-9A-F]+ +[0-9A-F]+ +[^ \r\n]+" lines "${exports}")
    set(text "LIBRARY ${lib}\nEXPORTS\n")
    foreach(line IN LISTS lines)
      string(REGEX REPLACE ".* ([^ ]+)$" "\\1" symbol "${line}")
      string(APPEND text "  ${symbol}\n")
    endforeach()
    file(WRITE "${def}" "${text}")
    execute_process(COMMAND "${MSVC_BIN}/lib.exe" /nologo /machine:x64 "/def:${def}"
      "/out:${CMAKE_BINARY_DIR}/${lib}.lib" OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
    target_link_libraries(${PROJECT_NAME} PRIVATE "${CMAKE_BINARY_DIR}/${lib}.lib")
  endforeach()
  file(WRITE "${CMAKE_BINARY_DIR}/obs-gen/obsconfig.h" "#pragma once\n")
  target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE "${CMAKE_BINARY_DIR}/obs-gen"
    "${OBS_SOURCE_DIR}/libobs" "${OBS_SOURCE_DIR}/UI/obs-frontend-api")
  target_compile_definitions(${PROJECT_NAME} PRIVATE UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_compile_options(${PROJECT_NAME} PRIVATE /W3 /utf-8 /MP /permissive- /Zc:__cplusplus)
  # DLL hanya menyimpan nama file pdb, bukan alamat folder komputer yang mem-build.
  target_link_options(${PROJECT_NAME} PRIVATE /PDBALTPATH:%_PDB%)
else()
  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${PROJECT_NAME} PRIVATE OBS::libobs OBS::obs-frontend-api)
  target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra)
  include(GNUInstallDirs)
  install(TARGETS ${PROJECT_NAME} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/obs-plugins)
  install(DIRECTORY data/ DESTINATION ${CMAKE_INSTALL_DATADIR}/obs/obs-plugins/${PROJECT_NAME})
endif()
