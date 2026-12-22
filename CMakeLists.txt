# This module is included by the Bok root build.
set(sources
    arithmetic/action.cpp
    arithmetic/action.h
    arithmetic/algorithm.cpp
    arithmetic/algorithm.h
    arithmetic/check.cpp
    arithmetic/check.h
    arithmetic/evaluate.cpp
    arithmetic/evaluate.h
    arithmetic/expression.cpp
    arithmetic/expression.h
    arithmetic/numeric.cpp
    arithmetic/numeric.h
    arithmetic/operand.cpp
    arithmetic/operand.h
    arithmetic/operation.cpp
    arithmetic/operation.h
    arithmetic/operation_set.cpp
    arithmetic/operation_set.h
    arithmetic/rewrite.cpp
    arithmetic/rewrite.h
    arithmetic/signature.cpp
    arithmetic/signature.h
    arithmetic/state.cpp
    arithmetic/state.h
    arithmetic/template.cpp
    arithmetic/template.h
    arithmetic/type.cpp
    arithmetic/type.h
    arithmetic/value.cpp
    arithmetic/value.h
)
add_library(bok_arithmetic STATIC ${sources})
target_include_directories(bok_arithmetic PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bok_arithmetic PUBLIC bok_common)

if(BUILD_TESTING)
    set(test_sources
        tests/expression.cpp
        tests/rewrite.cpp
        tests/type.cpp
        tests/unpack.cpp
    )
    if(test_sources)
        add_executable(bok_arithmetic_test ${test_sources})
        target_include_directories(bok_arithmetic_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
        target_link_libraries(bok_arithmetic_test PRIVATE bok_arithmetic bok_common GTest::gtest_main)
        add_test(NAME arithmetic COMMAND bok_arithmetic_test)
    endif()
endif()
