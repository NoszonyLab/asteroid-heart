add_library(heartcore STATIC engine.cpp engine.h stats.cpp stats.h store.cpp store.h types.h)
target_include_directories(heartcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(heartcore PUBLIC SQLite::SQLite3)
