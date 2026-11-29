# NorthRay Glyph's portable core (suite 0.186): symbol sets, SVG, TrueType, the shared catalogue. Tested everywhere;
# linked by the Glyph app and by the apps that pick its symbols up (Writing Studio, Capture).
add_library(glyphcore STATIC src/glyph.cpp src/shape.cpp src/svgin.cpp src/raster.cpp
  ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.engine.cpp
  ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.offset.cpp
  ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.rectclip.cpp)
target_include_directories(glyphcore PUBLIC include)
target_include_directories(glyphcore PRIVATE ${CMAKE_SOURCE_DIR}/libs/third_party ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/include)
if(MSVC)
  target_compile_options(glyphcore PRIVATE /W4 /utf-8)
else()
  target_compile_options(glyphcore PRIVATE -Wall -Wextra)
endif()
# Clipper2 (Boost licence) is its authors' code: built without our warnings.
set_source_files_properties(${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.engine.cpp
  ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.offset.cpp
  ${CMAKE_SOURCE_DIR}/libs/third_party/clipper2/src/clipper.rectclip.cpp PROPERTIES COMPILE_OPTIONS "-w")
