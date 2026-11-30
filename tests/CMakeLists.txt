find_package(doctest REQUIRED)
add_executable(test-core main.cpp test-engine.cpp test-store.cpp test-stats.cpp)
target_link_libraries(test-core heartcore doctest::doctest)
include(doctest)
doctest_discover_tests(test-core)

if (WITH_DAEMON)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME daemon COMMAND ${Python3_EXECUTABLE} -W ignore ${CMAKE_CURRENT_SOURCE_DIR}/test_daemon.py ${CMAKE_BINARY_DIR})
    set_tests_properties(daemon PROPERTIES TIMEOUT 300)
endif()


add_executable(heart-fill heart-fill.cpp)
target_link_libraries(heart-fill heartcore)
