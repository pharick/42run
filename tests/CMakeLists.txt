# ctest suite. Each test is a tiny executable with its own main(); no framework.
# Usage, once a test file exists:
#   run_add_test(test_math test_math.cpp)          # links engine
#   run_add_test(test_fs   test_fs.cpp LIBS platform)
function(run_add_test name)
    cmake_parse_arguments(ARG "" "" "LIBS" ${ARGN})
    add_executable(${name} ${ARG_UNPARSED_ARGUMENTS})
    target_link_libraries(${name} PRIVATE engine ${ARG_LIBS} project_warnings)
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endfunction()

# Tests land from M0.7 (fs) and M1.2 (math) onwards.
