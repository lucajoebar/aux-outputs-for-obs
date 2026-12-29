# Mittente OMT: usato dal plugin e dal programma di prova (tests/)

include_guard(GLOBAL)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  message(FATAL_ERROR "Il codec VMX di OMT si compila con Clang o MSVC, non con GCC")
endif()

set(_omt_dir "${CMAKE_CURRENT_LIST_DIR}/../../src/omt")

# Codec VMX di Open Media Transport (licenza MIT), così com'è pubblicato. Ogni file contiene il codice
# di una sola architettura e per le altre risulta vuoto.
add_library(
  omt-vmx
  STATIC
  "${_omt_dir}/vmx/vmxcodec.cpp"
  "${_omt_dir}/vmx/vmxcodec_x86.cpp"
  "${_omt_dir}/vmx/vmxcodec_avx2.cpp"
  "${_omt_dir}/vmx/vmxcodec_arm.cpp"
)
target_compile_definitions(omt-vmx PUBLIC VMX_STATIC)
target_compile_features(omt-vmx PRIVATE cxx_std_17)
set_target_properties(omt-vmx PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)

if(MSVC)
  # Le istruzioni AVX2 si usano tramite intrinsics, dopo aver controllato il processore
  target_compile_options(omt-vmx PRIVATE /w /O2)
else()
  target_compile_options(omt-vmx PRIVATE -w -O3)
  if(APPLE)
    target_compile_options(
      omt-vmx
      PRIVATE "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mlzcnt" "SHELL:-Xarch_x86_64 -mbmi"
    )
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    target_compile_options(omt-vmx PRIVATE -mavx2 -mlzcnt -mbmi)
  endif()
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(omt-vmx PRIVATE -fdeclspec)
  endif()
endif()
if(APPLE)
  set_target_properties(omt-vmx PROPERTIES XCODE_ATTRIBUTE_GCC_WARN_INHIBIT_ALL_WARNINGS YES)
endif()

function(target_link_omt target)
  target_link_libraries(${target} PRIVATE omt-vmx)
  if(WIN32)
    target_link_libraries(${target} PRIVATE ws2_32 dnsapi shell32 ole32 user32)
  elseif(NOT APPLE)
    # Linux: annuncio in rete tramite Avahi, se c'è
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(AVAHI QUIET IMPORTED_TARGET avahi-client)
      if(TARGET PkgConfig::AVAHI)
        target_link_libraries(${target} PRIVATE PkgConfig::AVAHI)
        target_compile_definitions(${target} PRIVATE AUX_OMT_AVAHI)
      endif()
    endif()
  endif()
endfunction()
