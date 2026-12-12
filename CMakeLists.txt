cmake_minimum_required(VERSION 3.20)
project(CedarDB VERSION 0.8.0 LANGUAGES C CXX)


set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CEDARDB_BUILD_TESTS "Build CedarDB tests" ON)
option(CEDARDB_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)

if(CEDARDB_ENABLE_SANITIZERS AND (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" OR CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang"))
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(cedardb
  src/status.c
  src/crc32.c
  src/index.c
  src/wal.c
  src/database.c
  src/query.c
  src/maintenance.c
  src/mutation.c
  src/snapshot.c
  src/lock.c
  src/batch.c
  src/page.c
  src/codec.c
  src/hash.c
  src/record.c
  src/diagnostics.c
  src/bytes.c
  src/storage.cpp
)
target_include_directories(cedardb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(cedardb PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(cedardb PRIVATE _POSIX_C_SOURCE=200809L _XOPEN_SOURCE=700)
target_compile_options(cedardb PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
target_link_libraries(cedardb PUBLIC)

add_executable(cedar src/cli.c src/native_sql.cpp)
target_link_libraries(cedar PRIVATE cedardb)
target_compile_definitions(cedar PRIVATE _POSIX_C_SOURCE=200809L)
target_compile_options(cedar PRIVATE -Wall -Wextra -Wpedantic)

if(CEDARDB_BUILD_TESTS)
  enable_testing()
  add_executable(cedardb_tests tests/test_db.c)
  target_link_libraries(cedardb_tests PRIVATE cedardb)
  target_compile_definitions(cedardb_tests PRIVATE _POSIX_C_SOURCE=200809L)
  target_compile_options(cedardb_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
  add_test(NAME cedardb_tests COMMAND cedardb_tests)
  add_executable(cedardb_feature_tests tests/test_features.c)
  target_link_libraries(cedardb_feature_tests PRIVATE cedardb)
  target_compile_definitions(cedardb_feature_tests PRIVATE _POSIX_C_SOURCE=200809L)
  target_compile_options(cedardb_feature_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
  add_test(NAME cedardb_feature_tests COMMAND cedardb_feature_tests)
  add_executable(cedardb_matrix_tests tests/test_matrix.c)
  target_link_libraries(cedardb_matrix_tests PRIVATE cedardb)
  target_compile_options(cedardb_matrix_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
  add_test(NAME cedardb_matrix_tests COMMAND cedardb_matrix_tests)
  add_test(NAME cedardb_sql_shell_tests COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sql.sh $<TARGET_FILE:cedar>)
  add_executable(cedardb_btree_tests tests/test_btree.cpp)
  target_compile_options(cedardb_btree_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
  add_test(NAME cedardb_btree_tests COMMAND cedardb_btree_tests)
  add_executable(cedardb_storage_tests tests/test_storage.cpp)
  target_include_directories(cedardb_storage_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_link_libraries(cedardb_storage_tests PRIVATE cedardb)
  target_compile_options(cedardb_storage_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
  add_test(NAME cedardb_storage_tests COMMAND cedardb_storage_tests)
endif()

install(TARGETS cedardb cedar)
install(DIRECTORY include/ DESTINATION include)
