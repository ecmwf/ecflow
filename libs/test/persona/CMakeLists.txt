# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

if (NOT ENABLE_SERVER)
  return() # Do not proceed if server is not enabled
endif ()

# A helper of the privileged Persona tests, running the start-up checks on its own process
ecflow_add_executable(
  TARGET
    s_persona_startup
  SOURCES
    PersonaStartup_main.cpp
  LIBS
    ecflow_all
  NOINSTALL
  CONDITION
    ENABLE_TESTS
  FORMAT
)

# The privileged Persona tests: they only run in the privileged test image (see docker/README.md), and report
# themselves skipped (exit status 77) elsewhere. They are not part of the nightly tests.
ecflow_add_test(
  TARGET
    s_persona
  LABELS
    integration privileged slow
  SOURCES
    # Test entry point
    TestPersona_main.cpp
    # Helpers
    PersonaEnvironment.hpp
    # Test sources
    TestPersona.Accounts.cpp
    TestPersona.Environment.cpp
    TestPersona.Jobs.cpp
    TestPersona.Personas.cpp
    TestPersona.Server.cpp
    TestPersona.Spawn.cpp
    TestPersona.Startup.cpp
    TestPersona.System.cpp
  LIBS
    ecflow_all
    test_scaffold
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    ${ADDITIONAL_BOOST_COMPONENTS}
  DEPENDS
    ecflow_server
    ecflow_client
    s_persona_startup
  DEFINITIONS
    # The helper running the start-up checks, wherever its target places it
    ECF_TEST_PERSONA_STARTUP_HELPER="$<TARGET_FILE:s_persona_startup>"
  ENVIRONMENT
    # The launched servers listen on ports reserved from this base (range 10000-10999)
    ECF_TEST_PERSONA_PORT_BASE=10000
  TEST_PROPERTIES
    SKIP_RETURN_CODE 77
    TIMEOUT 1800 # a backstop: every wait of the cases is bounded (the children of the harness, within 300 s)
  CONDITION
    ENABLE_TESTS
  FORMAT
)
