include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
# Keep gtest from installing itself alongside the project
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(gbm_test gbm_test.cpp)
target_link_libraries(gbm_test PRIVATE vol_core GTest::gtest_main)
vol_set_warnings(gbm_test)
gtest_discover_tests(gbm_test)

add_executable(csv_snapshot_test csv_snapshot_test.cpp)
target_link_libraries(csv_snapshot_test PRIVATE vol_adapters GTest::gtest_main)
target_compile_definitions(csv_snapshot_test PRIVATE
    VOL_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
vol_set_warnings(csv_snapshot_test)
gtest_discover_tests(csv_snapshot_test)

add_executable(daily_rv_test daily_rv_test.cpp)
target_link_libraries(daily_rv_test PRIVATE vol_core GTest::gtest_main)
vol_set_warnings(daily_rv_test)
gtest_discover_tests(daily_rv_test)

add_executable(ols_test ols_test.cpp)
target_link_libraries(ols_test PRIVATE vol_core GTest::gtest_main)
vol_set_warnings(ols_test)
gtest_discover_tests(ols_test)

add_executable(models_test models_test.cpp)
target_link_libraries(models_test PRIVATE vol_core GTest::gtest_main)
vol_set_warnings(models_test)
gtest_discover_tests(models_test)

add_executable(evaluation_test evaluation_test.cpp)
target_link_libraries(evaluation_test PRIVATE vol_core GTest::gtest_main)
vol_set_warnings(evaluation_test)
gtest_discover_tests(evaluation_test)

add_executable(csv_writer_test csv_writer_test.cpp)
target_link_libraries(csv_writer_test PRIVATE vol_adapters GTest::gtest_main)
vol_set_warnings(csv_writer_test)
gtest_discover_tests(csv_writer_test)

add_executable(run_test run_test.cpp)
target_link_libraries(run_test PRIVATE vol_app GTest::gtest_main)
vol_set_warnings(run_test)
gtest_discover_tests(run_test)
