# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

#
# Tests an option that every ecFlow program answers at once, without doing its work:
#   --version  exits with 0, and prints the version of ecFlow on standard output;
#   --help     exits with 0, and prints its help on standard output; so does -h;
# and, so that a help is told apart from an error, an unknown option fails (unless REJECTS_UNKNOWN is OFF).
# Each option is tried with the environment of the test, then without HOME.
#
# Expected variables (passed via -D on the command line):
#   PROGRAM  path to the program
#   OPTION   the option tested: version or help
#   VERSION  the version of ecFlow, e.g. 5.20.0
# Optional:
#   REJECTS_UNKNOWN  OFF for a program that ignores an unknown option (default: ON)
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
  set(expected_success TRUE)
  if(option STREQUAL "--no_such_option")
    set(expected_success FALSE)
  endif()
  execute_process(
    COMMAND ${ARGN} ${PROGRAM} ${option}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error
    TIMEOUT 30)
  get_filename_component(name "${PROGRAM}" NAME)
  set(context "${name} ${option} (${description})")
  if(NOT expected_success)
    # A failure is a non-zero exit status, not a timeout or a crash reported as a string
    if("${result}" STREQUAL "0" OR NOT "${result}" MATCHES "^[0-9]+$")
      message(SEND_ERROR "${context}: expected a failure, got ${result}; output: ${output}${error}")
    else()
      message(STATUS "${context}: ok (exit status ${result})")
    endif()
    return()
  endif()
  if(NOT "${result}" STREQUAL "0")
    message(SEND_ERROR "${context}: expected exit status 0, got ${result}; output: ${output}${error}")
    return()
  endif()
  if(option STREQUAL "--version" AND NOT output MATCHES "${version_pattern}")
    message(SEND_ERROR "${context}: the output does not hold the version ${VERSION}: ${output}")
    return()
  endif()
  if((option STREQUAL "--help" OR option STREQUAL "-h") AND NOT output MATCHES "[^ \t\r\n]")
    message(SEND_ERROR "${context}: no help on standard output; error output: ${error}")
    return()
  endif()
  message(STATUS "${context}: ok")
endfunction()

if(OPTION STREQUAL "version")
  expect("environment of the test" --version)
  expect("without HOME" --version ${CMAKE_COMMAND} -E env --unset=HOME)
elseif(OPTION STREQUAL "help")
  foreach(option --help -h)
    expect("environment of the test" ${option})
    expect("without HOME" ${option} ${CMAKE_COMMAND} -E env --unset=HOME)
  endforeach()
  if(NOT DEFINED REJECTS_UNKNOWN OR REJECTS_UNKNOWN)
    expect("environment of the test" --no_such_option)
  endif()
else()
  message(FATAL_ERROR "TestProgramOptions.cmake: unknown option '${OPTION}'")
endif()
