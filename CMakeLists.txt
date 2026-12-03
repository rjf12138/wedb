cmake_minimum_required(VERSION 3.10)

project(wedb VERSION 0.3.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_DEBUG_POSTFIX d)

# Compiler flags
set(CXX_FLAGS
    -g
    -ggdb
    -DCHECK_PTHREAD_RETURN_VALUE
    -D_FILE_OFFSET_BITS=64
    -march=native
    -rdynamic
    -O0 -Wall
    -DDEBUG
)
string(REPLACE ";" " " CMAKE_CXX_FLAGS "${CXX_FLAGS}")

# Output directories
set(EXECUTABLE_OUTPUT_PATH ${CMAKE_SOURCE_DIR}/output/debug/bin)
set(LIBRARY_OUTPUT_PATH ${CMAKE_SOURCE_DIR}/output/debug/lib)

# Source files
file(GLOB_RECURSE SRC_FILES
    ${CMAKE_SOURCE_DIR}/lsm/*.cc
    ${CMAKE_SOURCE_DIR}/lsm/*.cpp
    ${CMAKE_SOURCE_DIR}/lsm/*.cxx
    ${CMAKE_SOURCE_DIR}/lsm/*.c
)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/include)
include_directories(${CMAKE_SOURCE_DIR}/extern_inc)
include_directories(${CMAKE_SOURCE_DIR}/lsm)

# Link directories
link_directories(${CMAKE_SOURCE_DIR}/lib/debug)

# Build targets
add_executable(wedb
    ${CMAKE_SOURCE_DIR}/main/wedb_main.cc
    ${SRC_FILES}
)

add_executable(wedb_diag
    ${CMAKE_SOURCE_DIR}/main/wedb_diag.cc
    ${SRC_FILES}
)

add_executable(entry_test
    ${CMAKE_SOURCE_DIR}/tests/entry_test.cc
    ${SRC_FILES}
)

add_executable(bloom_test
    ${CMAKE_SOURCE_DIR}/tests/bloom_test.cc
    ${SRC_FILES}
)

add_executable(memtable_test
    ${CMAKE_SOURCE_DIR}/tests/memtable_test.cc
    ${SRC_FILES}
)

add_executable(wal_test
    ${CMAKE_SOURCE_DIR}/tests/wal_test.cc
    ${SRC_FILES}
)

add_executable(sstable_test
    ${CMAKE_SOURCE_DIR}/tests/sstable_test.cc
    ${SRC_FILES}
)

add_executable(db_test
    ${CMAKE_SOURCE_DIR}/tests/db_test.cc
    ${SRC_FILES}
)

add_executable(collections_test
    ${CMAKE_SOURCE_DIR}/tests/collections_test.cc
    ${SRC_FILES}
)

add_executable(db_stability_test
    ${CMAKE_SOURCE_DIR}/tests/db_stability_test.cc
    ${SRC_FILES}
)

add_executable(fault_injection_test
    ${CMAKE_SOURCE_DIR}/tests/fault_injection_test.cc
    ${SRC_FILES}
)

add_executable(stress_test
    ${CMAKE_SOURCE_DIR}/tests/stress_test.cc
    ${SRC_FILES}
)

# Include dirs for target wedb
target_include_directories(wedb PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(wedb PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(wedb PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target wedb_diag
target_include_directories(wedb_diag PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(wedb_diag PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(wedb_diag PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target entry_test
target_include_directories(entry_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(entry_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(entry_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target bloom_test
target_include_directories(bloom_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(bloom_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(bloom_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target memtable_test
target_include_directories(memtable_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(memtable_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(memtable_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target wal_test
target_include_directories(wal_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(wal_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(wal_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target sstable_test
target_include_directories(sstable_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(sstable_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(sstable_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target db_test
target_include_directories(db_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(db_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(db_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target collections_test
target_include_directories(collections_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(collections_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(collections_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target db_stability_test
target_include_directories(db_stability_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(db_stability_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(db_stability_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target fault_injection_test
target_include_directories(fault_injection_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(fault_injection_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(fault_injection_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Include dirs for target stress_test
target_include_directories(stress_test PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_include_directories(stress_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(stress_test PRIVATE ${CMAKE_SOURCE_DIR}/lsm)

# Legacy dependencies
target_link_libraries(wedb
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(wedb_diag
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(entry_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(bloom_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(memtable_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(wal_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(sstable_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(db_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(collections_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(db_stability_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(fault_injection_test
    algorithm
    basic
    gtest
    pthread
)
target_link_libraries(stress_test
    algorithm
    basic
    gtest
    pthread
)

