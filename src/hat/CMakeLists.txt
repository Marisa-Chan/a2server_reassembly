set(HAT_THRESHOLDS_INPUT "${CMAKE_CURRENT_SOURCE_DIR}/thresholds.txt")
set(HAT_THRESHOLDS_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/thresholds.generated.h")

add_custom_command(
  OUTPUT "${HAT_THRESHOLDS_OUTPUT}"
  COMMAND "${CMAKE_COMMAND}"
    "-DINPUT_FILE=${HAT_THRESHOLDS_INPUT}"
    "-DOUTPUT_FILE=${HAT_THRESHOLDS_OUTPUT}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_thresholds.cmake"
  DEPENDS "${HAT_THRESHOLDS_INPUT}"
  COMMENT "Generating header from ${HAT_THRESHOLDS_INPUT}"
  VERBATIM
)

add_custom_target(generate_threshold_header DEPENDS "${HAT_THRESHOLDS_OUTPUT}")

add_library(sqlite3 STATIC
  "${REPO_LIB_DIR}/sqlite/sqlite3.c"
)
target_include_directories(sqlite3 PUBLIC "${REPO_LIB_DIR}/sqlite")
set_target_properties(sqlite3 PROPERTIES
  MSVC_RUNTIME_LIBRARY "MultiThreaded"
)
target_compile_options(sqlite3 PRIVATE /W0)

add_library(redhat-lib STATIC
  BinaryStream.cpp
  CCharacter.cpp
  CRC_32.cpp
  character.cpp
  checkpoint.cpp
  circle.cpp
  client.cpp
  config.cpp
  db.cpp
  db_mysql.cpp
  db_sqlite.cpp
  hat2.cpp
  hat_runner.cpp
  kill_stats.cpp
  lgn.cpp
  listener.cpp
  login.cpp
  login_rate_limiter.cpp
  merge_items.cpp
  packet.cpp
  relic.cpp
  serialize.cpp
  server.cpp
  session.cpp
  sha1.cpp
  shelf.cpp
  socket.cpp
  sql.cpp
  status.cpp
  thresholds.cpp
  update_character.cpp
  utils.cpp
  version.cpp
)

add_dependencies(redhat-lib generate_threshold_header)

set(HAT_INTERNAL_INCLUDES
  "${CMAKE_CURRENT_BINARY_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${REPO_LIB_DIR}/dirent"
  "${REPO_LIB_DIR}/mysql/include"
)

target_include_directories(redhat-lib PRIVATE ${HAT_INTERNAL_INCLUDES})

target_link_libraries(redhat-lib PUBLIC
  a2core
  ws2_32
  sqlite3
  "${REPO_LIB_DIR}/mysql/lib/libmysql.lib"
)

target_compile_definitions(redhat-lib PRIVATE
  NOMINMAX
  _WINSOCK_DEPRECATED_NO_WARNINGS
  _CRT_SECURE_NO_WARNINGS
)

target_link_options(redhat-lib PUBLIC
  /NODEFAULTLIB:MSVCRT
)

add_executable(redhat
  redhat.cpp
)
target_include_directories(redhat PRIVATE ${HAT_INTERNAL_INCLUDES})
target_compile_definitions(redhat PRIVATE
  NOMINMAX
  _WINSOCK_DEPRECATED_NO_WARNINGS
  _CRT_SECURE_NO_WARNINGS
)
target_link_libraries(redhat PRIVATE redhat-lib delayimp.lib)
target_link_options(redhat PRIVATE /DELAYLOAD:libmysql.dll)
if(NOT A2_ASAN)
  target_link_options(redhat PRIVATE
    /DYNAMICBASE:NO
    /NXCOMPAT:NO
  )
endif()

add_executable(redhat-test
  test/alloc_tracker_test.cpp
  test/config_test.cpp
  test/control_test.cpp
  test/db_sqlite_test.cpp
  test/leak_regression_test.cpp
  test/shelf_test.cpp
  test/kill_stats_test.cpp
  test/login_rate_limiter_test.cpp
  test/login_test.cpp
  test/merge_items_test.cpp
  test/relic_test.cpp
  test/socket_log_test.cpp
  test/test.cpp
  ${REPO_LIB_DIR}/UnitTest++/AssertException.cpp
  ${REPO_LIB_DIR}/UnitTest++/AssertException.h
  ${REPO_LIB_DIR}/UnitTest++/CheckMacros.h
  ${REPO_LIB_DIR}/UnitTest++/Checks.cpp
  ${REPO_LIB_DIR}/UnitTest++/Checks.h
  ${REPO_LIB_DIR}/UnitTest++/CompositeTestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/CompositeTestReporter.h
  ${REPO_LIB_DIR}/UnitTest++/Config.h
  ${REPO_LIB_DIR}/UnitTest++/CurrentTest.cpp
  ${REPO_LIB_DIR}/UnitTest++/CurrentTest.h
  ${REPO_LIB_DIR}/UnitTest++/DeferredTestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/DeferredTestReporter.h
  ${REPO_LIB_DIR}/UnitTest++/DeferredTestResult.cpp
  ${REPO_LIB_DIR}/UnitTest++/DeferredTestResult.h
  ${REPO_LIB_DIR}/UnitTest++/ExceptionMacros.h
  ${REPO_LIB_DIR}/UnitTest++/ExecuteTest.h
  ${REPO_LIB_DIR}/UnitTest++/HelperMacros.h
  ${REPO_LIB_DIR}/UnitTest++/MemoryOutStream.cpp
  ${REPO_LIB_DIR}/UnitTest++/MemoryOutStream.h
  ${REPO_LIB_DIR}/UnitTest++/ReportAssert.cpp
  ${REPO_LIB_DIR}/UnitTest++/ReportAssert.h
  ${REPO_LIB_DIR}/UnitTest++/ReportAssertImpl.h
  ${REPO_LIB_DIR}/UnitTest++/RequireMacros.h
  ${REPO_LIB_DIR}/UnitTest++/RequiredCheckException.cpp
  ${REPO_LIB_DIR}/UnitTest++/RequiredCheckException.h
  ${REPO_LIB_DIR}/UnitTest++/RequiredCheckTestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/RequiredCheckTestReporter.h
  ${REPO_LIB_DIR}/UnitTest++/Test.cpp
  ${REPO_LIB_DIR}/UnitTest++/Test.h
  ${REPO_LIB_DIR}/UnitTest++/TestDetails.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestDetails.h
  ${REPO_LIB_DIR}/UnitTest++/TestList.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestList.h
  ${REPO_LIB_DIR}/UnitTest++/TestMacros.h
  ${REPO_LIB_DIR}/UnitTest++/TestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestReporter.h
  ${REPO_LIB_DIR}/UnitTest++/TestReporterStdout.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestReporterStdout.h
  ${REPO_LIB_DIR}/UnitTest++/TestResults.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestResults.h
  ${REPO_LIB_DIR}/UnitTest++/TestRunner.cpp
  ${REPO_LIB_DIR}/UnitTest++/TestRunner.h
  ${REPO_LIB_DIR}/UnitTest++/TestSuite.h
  ${REPO_LIB_DIR}/UnitTest++/ThrowingTestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/ThrowingTestReporter.h
  ${REPO_LIB_DIR}/UnitTest++/TimeConstraint.cpp
  ${REPO_LIB_DIR}/UnitTest++/TimeConstraint.h
  ${REPO_LIB_DIR}/UnitTest++/TimeHelpers.h
  ${REPO_LIB_DIR}/UnitTest++/UnitTest++.h
  ${REPO_LIB_DIR}/UnitTest++/UnitTestPP.h
  ${REPO_LIB_DIR}/UnitTest++/Win32/TimeHelpers.cpp
  ${REPO_LIB_DIR}/UnitTest++/Win32/TimeHelpers.h
  ${REPO_LIB_DIR}/UnitTest++/XmlTestReporter.cpp
  ${REPO_LIB_DIR}/UnitTest++/XmlTestReporter.h
)
target_link_libraries(redhat-test PRIVATE redhat-lib)
target_include_directories(redhat-test PRIVATE ${HAT_INTERNAL_INCLUDES} "${REPO_LIB_DIR}/UnitTest++")
target_compile_definitions(redhat-test PRIVATE
  NOMINMAX
  _WINSOCK_DEPRECATED_NO_WARNINGS
  _CRT_SECURE_NO_WARNINGS
)

foreach(TARGET redhat-lib redhat redhat-test)
  set_target_properties(${TARGET} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
  )
  target_compile_options(${TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:/MP>
    $<$<COMPILE_LANGUAGE:CXX>:/we4150>
  )
endforeach()

a2_apply_diag_flags(redhat-lib FALSE)
a2_apply_diag_flags(redhat TRUE)
a2_apply_diag_flags(redhat-test TRUE)

foreach(TARGET redhat redhat-test)
  set_target_properties(${TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
  )
  add_custom_command(
    TARGET ${TARGET}
    POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${REPO_LIB_DIR}/mysql/lib/libmysql.dll"
      "$<TARGET_FILE_DIR:${TARGET}>/libmysql.dll"
  )
endforeach()

add_custom_command(
  TARGET redhat-test
  POST_BUILD
  COMMAND "$<TARGET_FILE:redhat-test>"
)
