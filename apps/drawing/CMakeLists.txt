# NorthRay Drawing (suite 0.194): painting and map-making, drawn with cjui like the other NorthRay apps. Its pictures
# are made by libs/drawcore (tested everywhere); finished art and maps go into the Writing Studio library (studiocore).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NRG_VERSION)
string(STRIP "${NRG_VERSION}" NRG_VERSION)
string(REPLACE "." "," NRG_VERSION_COMMAS "${NRG_VERSION}.0")

if(NOT WIN32)
  return()
endif()

configure_file(src/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/version.hpp @ONLY)
configure_file(resources/app.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc @ONLY)

# Map lettering: open-licence fonts from Writing Studio's set, shipped beside the app (fonts\).
set(NRD_FONTS ${CMAKE_CURRENT_BINARY_DIR}/fonts)
file(REMOVE_RECURSE ${NRD_FONTS})
foreach(F cinzel im-fell-english eb-garamond medievalsharp uncial-antiqua source-sans-3 crimson-text)
  file(COPY ${CMAKE_SOURCE_DIR}/apps/studio/fonts/${F} DESTINATION ${NRD_FONTS})
endforeach()

add_executable(NorthRayDrawing WIN32
  src/main.cpp
  src/drawing_window.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc
)
target_include_directories(NorthRayDrawing PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/generated ${CMAKE_SOURCE_DIR}/libs/third_party)
target_link_libraries(NorthRayDrawing PRIVATE drawcore studiocore cjui cjcore ole32 shell32 uuid)
if(MSVC)
  target_compile_options(NorthRayDrawing PRIVATE /W4 /utf-8)
else()
  target_compile_options(NorthRayDrawing PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type)
  target_link_options(NorthRayDrawing PRIVATE -static -municode)
endif()

add_custom_command(TARGET NorthRayDrawing POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/licenses $<TARGET_FILE_DIR:NorthRayDrawing>/licenses
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${NRD_FONTS} $<TARGET_FILE_DIR:NorthRayDrawing>/fonts)

add_custom_command(TARGET NorthRayDrawing POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DID=drawing -DVERSION=${NRG_VERSION} -DEXE=$<TARGET_FILE:NorthRayDrawing>
          -DOUT=${CMAKE_BINARY_DIR}/launcher/packages/drawing
          "-DEXTRA_DIRS=${CMAKE_CURRENT_SOURCE_DIR}/licenses::${NRD_FONTS}"
          -P ${CMAKE_SOURCE_DIR}/cmake/make-package.cmake
  COMMENT "Packaging NorthRay Drawing")
