# Motor de tweaks: C++ puro (sem Qt, sem Windows). Testável em qualquer sistema.
add_library(vytrix_engine STATIC TweakEngine.cpp)
target_include_directories(vytrix_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
