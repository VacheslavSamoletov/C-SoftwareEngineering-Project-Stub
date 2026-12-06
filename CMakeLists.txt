cmake_minimum_required(VERSION 3.16)

project(moex_vol CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Helps VS Code IntelliSense understand the project
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Strict warnings for our own targets only (not for FetchContent dependencies)
function(vol_set_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Core: math and domain types, no I/O
add_library(vol_core STATIC
    src/core/gbm.cpp
    src/core/daily_rv.cpp
    src/core/ols.cpp
    src/core/naive_model.cpp
    src/core/har_model.cpp
    src/core/evaluation.cpp)
target_include_directories(vol_core PUBLIC src/core)
vol_set_warnings(vol_core)

# Adapters: file formats (CSV snapshot), depends on the core
add_library(vol_adapters STATIC
    src/adapters/csv_snapshot.cpp
    src/adapters/csv_writer.cpp)
target_include_directories(vol_adapters PUBLIC src/adapters)
target_link_libraries(vol_adapters PUBLIC vol_core)
vol_set_warnings(vol_adapters)

add_executable(main src/main.cpp)
target_link_libraries(main PRIVATE vol_core)
vol_set_warnings(main)

# Fitness function: the core must stay free of I/O (AGENTS.md, "Architecture").
# Dependencies point inward, so vol_core must never link to the adapters
# or to network libraries. Fail at configure time if someone adds such a link.
get_target_property(VOL_CORE_LINKS vol_core LINK_LIBRARIES)
if(VOL_CORE_LINKS)
    foreach(lib IN LISTS VOL_CORE_LINKS)
        if(lib MATCHES "vol_adapters|[Cc][Uu][Rr][Ll]")
            message(FATAL_ERROR
                "Architecture violation: vol_core links to '${lib}'. "
                "The core must not depend on adapters or network libraries "
                "(see AGENTS.md, section about architecture).")
        endif()
    endforeach()
endif()

enable_testing()
add_subdirectory(tests)
add_subdirectory(benchmarks)
