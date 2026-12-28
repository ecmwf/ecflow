# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

if (NOT ENABLE_SERVER)
  return() # Do not proceed if server is not enabled
endif ()

ecflow_add_test(
  TARGET
    s_foolproof
  LABELS
    integration nightly fast
  SOURCES
    # Test entry point
    TestFoolproof_main.cpp # test entry point
    # Helpers shared with the server start-up tests
    ServerStartup.hpp
    # Test sources
    TestFoolproof.Basic.cpp
    TestFoolproof.InLimit.cpp
    TestFoolproof.Mirror.cpp
    TestFoolproof.NodeExtern.cpp
    TestFoolproof.PasswordsAndWhiteLists.cpp
    TestFoolproof.Scaffold.cpp
  LIBS
    ecflow_all
    test_scaffold
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  DEPENDS
    ecflow_server
    ecflow_client
  ARGS
    --random=1
  CONDITION
    ENABLE_TESTS
  FORMAT
)

if (TARGET s_foolproof)
  # Some test cases run in a new process of the test program
  target_compile_definitions(s_foolproof
    PRIVATE
      ECF_TEST_FOOLPROOF_PROGRAM="$<TARGET_FILE:s_foolproof>"
  )
endif ()

ecflow_add_test(
  TARGET
    s_foolproof.server_startup
  LABELS
    integration nightly slow
  SOURCES
    # Test entry point
    TestServerStartup_main.cpp # test entry point
    # Helpers shared by the server start-up tests
    ServerStartup.hpp
    # Test sources
    TestFoolproof.ServerConfigurationFile.cpp
    TestFoolproof.ServerListenReport.cpp
    TestFoolproof.ServerLogCommands.cpp
    TestFoolproof.ServerObservability.cpp
    TestFoolproof.ServerOptions.cpp
    TestFoolproof.ServerPermissions.cpp
    TestFoolproof.ServerPaths.cpp
    TestFoolproof.ServerRecovery.cpp
    TestFoolproof.ServerReload.cpp
    TestFoolproof.ServerSecurity.cpp
    TestFoolproof.ServerSsl.cpp
    TestFoolproof.ServerValidation.cpp
  LIBS
    ecflow_all
    test_scaffold
    $<$<BOOL:${OPENSSL_FOUND}>:OpenSSL::SSL> # The SSL tests generate their certificates
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  DEPENDS
    ecflow_server
    ecflow_client
  ARGS
    --random=1
  ENVIRONMENT
    # The launched servers listen on ports reserved from this base (range 17000-17999)
    ECF_TEST_SERVER_STARTUP_PORT_BASE=17000
  CONDITION
    ENABLE_TESTS
  FORMAT
)
