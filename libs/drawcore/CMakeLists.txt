# NorthRay Drawing's portable core (suite 0.193): tiled layers with shared undo, anti-aliased shapes, brushes and map
# brushes, the composite, text from fonts (FreeType), and the .nrdraw file. Tested everywhere; linked by NorthRay Drawing.
add_library(drawcore STATIC src/core.cpp src/brush.cpp src/shapes.cpp src/files.cpp)
target_include_directories(drawcore PUBLIC include)
target_include_directories(drawcore PRIVATE ${CMAKE_SOURCE_DIR}/libs/third_party ${CMAKE_SOURCE_DIR}/libs/third_party/miniz)
target_link_libraries(drawcore PRIVATE miniz freetype)
if(MSVC)
  target_compile_options(drawcore PRIVATE /W4 /utf-8)
else()
  target_compile_options(drawcore PRIVATE -Wall -Wextra)
endif()
