# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

#
# The options that every ecFlow program answers at once, tested on each program built, as
# u_program_options.<program>.<option>. ecflow_standalone is left out: it has no such options.
#

# Registers the test u_program_options.<name>.<option> of the program at the given path; the version printed must be
# exactly that of ecflow_client
function(ecflow_add_program_option_test name path option rejects_unknown)
  # Further -D settings of the script, as KEY=VALUE, e.g. HELP_OPTIONS=-h
  set(extra)
  foreach(setting ${ARGN})
    list(APPEND extra "-D${setting}")
  endforeach()
  ecflow_add_test(
    TARGET
      u_program_options.${name}.${option}
    LABELS
      unit nightly fast
    COMMAND
      ${CMAKE_COMMAND}
    ARGS
      -DPROGRAM=${path}
      -DOPTION=${option}
      -DVERSION=${ecflow_VERSION}
      -DREFERENCE=$<TARGET_FILE:ecflow_client>
      -DREJECTS_UNKNOWN=${rejects_unknown}
      ${extra}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/TestProgramOptions.cmake
    CONDITION
      ENABLE_TESTS
  )
endfunction()

# Registers the test of the given option for each of the given programs (CMake targets)
function(ecflow_add_program_options_test option)
  foreach(program ${ARGN})
    # ecflow_ui.x ignores an unknown option, and starts the user interface
    set(rejects_unknown ON)
    if (program STREQUAL "ecflow_ui.x")
      set(rejects_unknown OFF)
    endif ()
    ecflow_add_program_option_test(${program} $<TARGET_FILE:${program}> ${option} ${rejects_unknown})
  endforeach()
endfunction()

set(programs ecflow_client)
if (ENABLE_SERVER)
  list(APPEND programs ecflow_server)
endif ()
if (ENABLE_HTTP)
  list(APPEND programs ecflow_http)
endif ()
if (ENABLE_UDP)
  list(APPEND programs ecflow_udp ecflow_udp_client)
endif ()
if (ENABLE_UI)
  list(APPEND programs ecflow_ui.x) # defined later, under Viewer/, which the generator expressions allow
endif ()

ecflow_add_program_options_test(version ${programs})
ecflow_add_program_options_test(help ${programs})

if (ENABLE_UI)
  # The script ecflow_ui, which starts ecflow_ui.x, prints the version of ecflow_ui.x, and shows it in its help;
  # its help option is -h only, and it passes over any option it does not know (starting the user interface)
  ecflow_add_program_option_test(ecflow_ui ${CMAKE_BINARY_DIR}/bin/ecflow_ui version OFF)
  ecflow_add_program_option_test(ecflow_ui ${CMAKE_BINARY_DIR}/bin/ecflow_ui help OFF HELP_OPTIONS=-h HELP_SHOWS_VERSION=ON)
endif ()
