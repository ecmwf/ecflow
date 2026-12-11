# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

#
# Tests an option that every ecFlow program answers at once, without doing its work:
#   --version  exits with 0, and prints the version of ecFlow on standard output.
# The option is tried with the environment of the test, then without HOME.
#
# Expected variables (passed via -D on the command line):
#   PROGRAM  path to the program
#   OPTION   the option tested: version
#   VERSION  the version of ecFlow, e.g. 5.20.0
#

foreach(var PROGRAM OPTION VERSION)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "TestProgramOptions.cmake: ${var} is not set")
  endif()
endforeach()

# The version, as a whole: neither preceded nor followed by a digit or a dot (5.20.0 is not 5.20.01, nor 15.20.0)
string(REPLACE "." "\\." version_pattern "${VERSION}")
set(version_pattern "(^|[^0-9.])${version_pattern}([^0-9.]|$)")

# Runs the program with the given option, by the given command prefix, and checks its exit status and its output
function(expect description option)
  execute_process(
    COMMAND ${ARGN} ${PROGRAM} ${option}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    TIMEOUT 30)
  get_filename_component(name "${PROGRAM}" NAME)
  set(context "${name} ${option} (${description})")
  if(NOT "${result}" STREQUAL "0")
    message(SEND_ERROR "${context}: expected exit status 0, got ${result}; output: ${output}${error}")
    return()
  endif()
  if(option STREQUAL "--version" AND NOT output MATCHES "${version_pattern}")
    message(SEND_ERROR "${context}: the output does not hold the version ${VERSION}: ${output}")
    return()
  endif()
  message(STATUS "${context}: ok")
endfunction()

if(OPTION STREQUAL "version")
  expect("environment of the test" --version)
  expect("without HOME" --version ${CMAKE_COMMAND} -E env --unset=HOME)
else()
  message(FATAL_ERROR "TestProgramOptions.cmake: unknown option '${OPTION}'")
endif()
