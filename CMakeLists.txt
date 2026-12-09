cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets Core)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE src/plugin-main.cpp src/aux_output.cpp src/aux_output.hpp src/aux_pattern.cpp src/aux_pattern.hpp src/aux_common.cpp src/aux_common.hpp src/aux_bar.cpp src/aux_bar.hpp src/aux_dock.cpp src/aux_dock.hpp src/aux_hotkeys.cpp src/aux_hotkeys.hpp src/aux_websocket.cpp src/aux_websocket.hpp src/aux_net.cpp src/aux_net.hpp src/obs-websocket-api.h
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

# Metadati per il Plugin Manager di OBS (32+): nome, versione e id. OBS cerca manifest.json nella
# cartella dati del plugin (data\ su Windows, Contents/Resources nel bundle macOS).
configure_file(cmake/common/resources/manifest.json.in "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" @ONLY)
target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_BINARY_DIR}/manifest.json")

# Librerie OMT (libomt + codec libvmx, licenza MIT) da installare accanto al plugin: la build le
# scarica dalla release ufficiale e passa la cartella qui. Senza, l'uscita OMT resta non disponibile.
set(AUX_OMT_DIR "" CACHE PATH "Cartella con libomt e libvmx da includere nel plugin")
if(AUX_OMT_DIR)
  if(OS_WINDOWS)
    install(FILES "${AUX_OMT_DIR}/libomt.dll" "${AUX_OMT_DIR}/libvmx.dll" DESTINATION "${CMAKE_PROJECT_NAME}")
    install(FILES src/omt/LICENSE.txt DESTINATION "${CMAKE_PROJECT_NAME}/data" RENAME OMT-LICENSE.txt)
  elseif(OS_MACOS)
    set(_aux_omt_libs "${AUX_OMT_DIR}/libomt.dylib" "${AUX_OMT_DIR}/libvmx.dylib")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${_aux_omt_libs})
    set_source_files_properties(${_aux_omt_libs} PROPERTIES MACOSX_PACKAGE_LOCATION MacOS)
    # Stesso nome che su Windows: nel bundle "LICENSE.txt" da solo non direbbe di chi è
    configure_file(src/omt/LICENSE.txt "${CMAKE_CURRENT_BINARY_DIR}/OMT-LICENSE.txt" COPYONLY)
    target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_BINARY_DIR}/OMT-LICENSE.txt")
  endif()
endif()
