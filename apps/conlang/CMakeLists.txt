# NorthRay Conlang (suite 0.192): constructed languages' sounds, words, grammar and history, drawn with cjui like the other
# NorthRay apps. Its languages live in the Writing Studio library (studiocore's conlang and phono, tested everywhere); the
# app builds on Windows.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NRG_VERSION)
string(STRIP "${NRG_VERSION}" NRG_VERSION)
string(REPLACE "." "," NRG_VERSION_COMMAS "${NRG_VERSION}.0")

if(NOT WIN32)
  return()
endif()

configure_file(src/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.hpp @ONLY)
configure_file(resources/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc @ONLY)

add_executable(NorthRayConlang WIN32
  src/main.cpp
  src/conlang_window.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc
)
target_include_directories(NorthRayConlang PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/generated ${CMAKE_SOURCE_DIR}/libs/third_party)
target_link_libraries(NorthRayConlang PRIVATE studiocore cjui cjcore ole32 shell32 uuid winmm)
if(MSVC)
  target_compile_options(NorthRayConlang PRIVATE /W4 /utf-8)
else()
  target_compile_options(NorthRayConlang PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type)
  target_link_options(NorthRayConlang PRIVATE -static -municode)
endif()

add_custom_command(TARGET NorthRayConlang POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/licenses $<TARGET_FILE_DIR:NorthRayConlang>/licenses)

add_custom_command(TARGET NorthRayConlang POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DID=conlang -DVERSION=${NRG_VERSION} -DEXE=$<TARGET_FILE:NorthRayConlang>
          -DOUT=${CMAKE_BINARY_DIR}/launcher/packages/conlang
          "-DEXTRA_DIRS=${CMAKE_CURRENT_SOURCE_DIR}/licenses"
          -P ${CMAKE_SOURCE_DIR}/cmake/make-package.cmake
  COMMENT "Packaging NorthRay Conlang")
