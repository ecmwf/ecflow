# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

add_subdirectory(test/harness)

set(test_srcs
  # Sources
  test/TestAlterCmd.cpp
  test/TestAlterCmdRepeat.cpp
  test/TestArchiveAndRestoreCmd.cpp
  test/TestBase_main.cpp # test entry point
  test/TestCheckCmd.cpp
  test/TestClassification.cpp
  test/TestClientHandleCmd.cpp
  test/TestClientOptionsParser.cpp
  test/TestClientWithReplacedSocket.cpp
  test/TestCmd.cpp
  test/TestConnectionDiagnosis.cpp
  test/TestConnectionDiagnosisAgainstPeers.cpp
  test/TestDeleteNodeCmd.cpp
  test/TestAuthorisationModes.cpp
  test/TestDenial.cpp
  test/TestErrorCode.cpp
  test/TestMockServerIdentity.cpp
  test/TestForceCmd.cpp
  test/TestFiltering.cpp
  test/TestFreeDepCmd.cpp
  test/TestHandleFiltering.cpp
  test/TestPermissionsChangeSync.cpp
  test/TestHelpCatalog.cpp
  test/TestIncrementalFiltering.cpp
  test/TestInLimitAndLimit.cpp
  test/TestInLimitParsing.cpp
  test/TestListingFiltering.cpp
  test/TestLogCmd.cpp
  test/TestMeterCmd.cpp
  test/TestMirrorCommands.cpp
  test/TestPermissions.cpp
  test/TestPersonaAlter.cpp
  test/TestPersonaCmd.cpp
  test/TestProgramOptions.cpp
  test/TestQueryCmd.cpp
  test/TestQueueCmd.cpp
  test/TestReplaceNodeCmd.cpp
  test/TestRequest.cpp
  test/TestRequeueNodeCmd.cpp
  test/TestResolveDependencies.cpp
  test/TestSpecificIssues.cpp
  test/TestSNewsCmd.cpp
  test/TestSSyncCmd.cpp
  test/TestSSyncCmdOrder.cpp
  test/TestSSyncCmdPersona.cpp
  test/TestSSyncCmd_CH1.cpp
  test/TestStatsCmd.cpp
  test/TestTimeSeriesUserCommands.cpp
  test/TestUserNameAuthentication.cpp
)

ecflow_add_test(
  TARGET
    u_base
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  INCLUDES
    ../node/test
  LIBS
    ecflow_all
    test_scaffold
    test_harness.base
    Threads::Threads
    ${CMAKE_DL_LIBS}
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
  TEST_DEPENDS
    u_parser
  CONDITION
    ENABLE_TESTS
  FORMAT
)

# The following is not technically a test (as it makes no checks),
# but a tool to measure the time it takes to generate a job file
if (ENABLE_ALL_TESTS)
  set(test_srcs
    # Sources
    test/TestJobGenPerf.cpp
  )

  ecflow_add_test(
    TARGET
      p_job_gen
    LABELS
      performance
      manual # requires command line argument: p_job_gen <path-to-definition-file>
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      test_harness.base
      Threads::Threads
    CONDITION
      ENABLE_TESTS
    FORMAT
  )
endif()
