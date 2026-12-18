# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# ========================================================================
# EXE ecflow_client, if OpenSSL not enabled ${OPENSSL_LIBRARIES}, is empty

ecflow_add_executable(
  TARGET
    ecflow_client
  SOURCES
    src/ecflow/client/ClientMain.cpp
  LIBS
    ecflow_all
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
  FORMAT
)

# Override default behaviour that add RPATHS during install
# The only thing that seem to work is set INSTALL_RPATH to ""
# Using SKIP_BUILD_RPATH,BUILD_WITH_INSTALL_RPATH,INSTALL_RPATH_USE_LINK_PATH
# had no effect
#
SET_TARGET_PROPERTIES(ecflow_client
  PROPERTIES
    INSTALL_RPATH ""
)

# use, i.e. don't skip the full RPATH for the build tree
#SET(CMAKE_SKIP_BUILD_RPATH  FALSE)

# when building, don't use the install RPATH already
# (but later on when installing)
#SET(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)

# the RPATH to be used when installing
#SET(CMAKE_INSTALL_RPATH "")

# don't add the automatically determined parts of the RPATH
# which point to directories outside the build tree to the install RPATH
#SET(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)

add_subdirectory(test/harness)

# ================================================================================
# Test (Unit) - does not require server to be running
set(test_srcs
  # Sources
  test/TestClient_main.cpp # test entry point
  test/TestClientOptions.cpp
  test/TestClientRefusedRequests.cpp
  test/TestHelp.cpp
  test/TestClientInterface.cpp
  test/TestClientConfigurations.cpp
  test/TestClientEnvironment.cpp
  test/TestClientHttpTimeout.cpp
  test/TestClientPasswordFiles.cpp
  test/TestClientRetry.cpp
  test/TestClientToken.cpp
  test/TestHostsFile.cpp
  test/TestInitAddVariables.cpp
  test/TestLifeCycle.cpp
  test/TestJobGenOnly.cpp
  test/TestPersonaOlderServer.cpp
  test/TestRtt.cpp
  test/TestUrlCmd.cpp
)

ecflow_add_test(
  TARGET
    u_client
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  INCLUDES
    ../base/test
    ../node/test
  LIBS
    ecflow_all
    test_scaffold
    test_harness.base
    test_harness.client
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
  DEPENDS
    ecflow_all
  TEST_DEPENDS
    u_base
  CONDITION
    ENABLE_TESTS
  FORMAT
)

# The scripts generating the command reference (docs/client_api): the roles of each command, the validation of the
# manifest, and the parity of the generated help with ecflow_client --help
ecflow_add_test(
  TARGET
    py3_u_client_api_docs
  LABELS
    unit python nightly fast
  TYPE PYTHON
  ARGS
    -m pytest ${ecflow_SOURCE_DIR}/docs/client_api/test_client_api.py -v -p no:cacheprovider
  ENVIRONMENT
    ECFLOW_CLIENT=$<TARGET_FILE:ecflow_client>
  TEST_DEPENDS
    u_base
  CONDITION
    ENABLE_TESTS
)

# Every user command class registered by the client is documented in command_internals.rst, mapped by build.py, and
# round-tripped by TestRequest.cpp
ecflow_add_test(
  TARGET
    py3_u_client_api_coverage
  LABELS
    unit python nightly fast
  TYPE PYTHON
  ARGS
    -m pytest ${ecflow_SOURCE_DIR}/docs/client_api/test_command_coverage.py -v -p no:cacheprovider
  ENVIRONMENT
    ECFLOW_SOURCE_DIR=${ecflow_SOURCE_DIR}
  CONDITION
    ENABLE_TESTS
)

# ================================================================================
# TEST (Integration) - requires server to be running

if (ENABLE_SERVER)
  set(test_srcs
    # Sources
    test/TestClient_main.cpp # test entry point
    test/TestAlterRepeat.cpp
    test/TestClientTimeout.cpp
    test/TestClientHandleCmd.cpp
    test/TestClientRetryAgainstServer.cpp
    test/TestConnectionDiagnosisAgainstServer.cpp
    test/TestCheckPtDefsCmd.cpp
    test/TestCustomUser.cpp
    test/TestPermissionsBenchmarkHelpers.cpp
    test/TestPermissionsAcceptance.cpp
    test/TestPermissionsCommand.cpp
    test/TestPermissionsTransfers.cpp
    test/TestPermissionsAudit.cpp
    test/TestPermissionsAuthorisation.cpp
    test/TestPermissionsDenial.cpp
    test/TestPermissionsNodeRoles.cpp
    test/TestPermissionsRoles.cpp
    test/TestPermissionsStartup.cpp
    test/TestPermissionsStats.cpp
    test/TestPermissionsFiltering.cpp
    test/TestPermissionsHarness.cpp
    test/TestPermissionsLifecycle.cpp
    test/TestPermissionsLimits.cpp
    test/TestGroupCmd.cpp
    test/TestInvokeServer.cpp
    test/TestJobOutlivesServer.cpp
    test/TestLoadDefsCmd.cpp
    test/TestLogAndCheckptErrors.cpp
    test/TestPasswdFile.cpp
    test/TestPersonaCmd.cpp
    test/TestPersonaDefinitions.cpp
    test/TestPlugCmd.cpp
    test/TestServer.cpp
    test/TestServerAndLifeCycle.cpp
    test/TestServerLoad.cpp
    test/TestSignalSIGTERM.cpp
    test/TestUserNameModelAgainstServer.cpp
    test/TestWhiteListFile.cpp
  )
endif()

ecflow_add_test(
  TARGET
    s_client
  LABELS
    integration nightly slow
  SOURCES
    ${test_srcs}
  INCLUDES
    ../base/test
    ../node/test
  LIBS
    ecflow_all
    test_scaffold
    test_harness.base
    test_harness.client
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
  DEPENDS
    ecflow_server # the server is launched to support tests
  TEST_DEPENDS
    u_base
  CONDITION
    ENABLE_SERVER AND ENABLE_TESTS
  FORMAT
)

ecflow_add_test(
  TARGET
    s_aviso
  LABELS
    integration nightly slow
  SOURCES
    test/aviso/TestAvisoAgainstServer_main.cpp # test entry point
    test/aviso/TestAvisoAgainstServer.cpp
  LIBS
    ecflow_all
    test_scaffold
    test_harness.base
    test_harness.client
    test_harness.aviso
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
  DEPENDS
    ecflow_server # the server is launched to support tests
  ENVIRONMENT
    # The local Aviso server listens on a port reserved from this base
    # (range 18500-18999; u_service_aviso_backend uses 18000-18499)
    ECF_TEST_AVISO_PORT_BASE=18500
  CONDITION
    ENABLE_TESTS AND ENABLE_AVISO
  FORMAT
)

if (ENABLE_ALL_TESTS AND ENABLE_SERVER)
  #
  # Simple stand alone test
  #
  ecflow_add_test(
    TARGET
      p_large_defs
    LABELS
      performance
      manual # requires manual definition of env var ECF_TEST_DEFS_DIR
    SOURCES
      # Sources
      test/TestSinglePerf.cpp
      test/TestSinglePerf_main.cpp # test entry point
    INCLUDES
      ../base/test
    LIBS
      ecflow_all
      test_scaffold
      test_harness.base
      test_harness.client
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
      $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
    DEPENDS
      ecflow_server # the server is launched to support tests
    TEST_DEPENDS
      u_base
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

  #
  # Benchmark of the Permissions attributes; the results are printed and written to permissions_benchmark.json
  #
  ecflow_add_test(
    TARGET
      p_permissions
    LABELS
      performance
      manual # run on request, see the parameters in the source
    SOURCES
      # Sources
      test/TestPermissionsBenchmark.cpp
      test/TestPermissionsBenchmark_main.cpp # test entry point
    LIBS
      ecflow_all
      test_scaffold
      test_harness.base
      test_harness.client
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
      $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
    DEPENDS
      ecflow_server # the server is launched to support tests
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

  #
  # test migration
  #
  ecflow_add_test(
    TARGET
      m_migration
    LABELS
      migration
      manual # requires command line argument: m_test_migration <>
    SOURCES
      # Sources
      test/TestMigration.cpp
      test/TestMigration_main.cpp # test entry point
    INCLUDES
      ../base/test
    LIBS
      ecflow_all
      test_scaffold
      test_harness.base
      test_harness.client
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
      $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL>
    DEPENDS
      ecflow_server # the server is launched to support tests
    TEST_DEPENDS
      u_base
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

endif()

# ===================================================================
# install
# ===================================================================
install (TARGETS ecflow_client DESTINATION bin)
