# NorthRay Glyph (suite 0.186): a symbol designer, drawn with cjui like the other NorthRay apps. Its portable core is
# libs/glyphcore (tested everywhere); the app builds on Windows.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NRG_VERSION)
string(STRIP "${NRG_VERSION}" NRG_VERSION)
string(REPLACE "." "," NRG_VERSION_COMMAS "${NRG_VERSION}.0")

if(NOT WIN32)
  return()
endif()

configure_file(src/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.hpp @ONLY)
configure_file(resources/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc @ONLY)

add_executable(NorthRayGlyph WIN32
  src/main.cpp
  src/glyph_window.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc
)
target_include_directories(NorthRayGlyph PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(NorthRayGlyph PRIVATE glyphcore miniz cjui cjcore ole32 shell32 uuid)
if(MSVC)
  target_compile_options(NorthRayGlyph PRIVATE /W4 /utf-8)
else()
  target_compile_options(NorthRayGlyph PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type)
  target_link_options(NorthRayGlyph PRIVATE -static -municode)
endif()

add_custom_command(TARGET NorthRayGlyph POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/licenses $<TARGET_FILE_DIR:NorthRayGlyph>/licenses)

add_custom_command(TARGET NorthRayGlyph POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DID=glyph -DVERSION=${NRG_VERSION} -DEXE=$<TARGET_FILE:NorthRayGlyph>
          -DOUT=${CMAKE_BINARY_DIR}/launcher/packages/glyph
          "-DEXTRA_DIRS=${CMAKE_CURRENT_SOURCE_DIR}/licenses"
          -P ${CMAKE_SOURCE_DIR}/cmake/make-package.cmake
  COMMENT "Packaging NorthRay Glyph")
