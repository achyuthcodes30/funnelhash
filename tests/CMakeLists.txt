include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/heads/main.zip
)
FetchContent_MakeAvailable(googletest)

add_executable(funnelhash_tests
    test.cpp
)

target_link_libraries(funnelhash_tests
    PRIVATE
        funnelhash
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(funnelhash_tests)

