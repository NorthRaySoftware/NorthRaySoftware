# NorthRay Glyph's portable core (suite 0.186): symbol sets, SVG, TrueType, the shared catalogue. Tested everywhere;
# linked by the Glyph app and by the apps that pick its symbols up (Writing Studio, Capture).
add_library(glyphcore STATIC src/glyph.cpp)
target_include_directories(glyphcore PUBLIC include)
target_include_directories(glyphcore PRIVATE ${CMAKE_SOURCE_DIR}/libs/third_party)
if(MSVC)
  target_compile_options(glyphcore PRIVATE /W4 /utf-8)
else()
  target_compile_options(glyphcore PRIVATE -Wall -Wextra)
endif()
