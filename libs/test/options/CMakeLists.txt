# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

#
# The options that every ecFlow program answers at once, tested on each program built, as
# u_program_options.<program>.<option>. ecflow_standalone is left out: it has no such options.
#

# Registers the test of the given option for each of the given programs (CMake targets)
function(ecflow_add_program_options_test option)
  foreach(program ${ARGN})
    # ecflow_ui.x ignores an unknown option, and starts the user interface
    set(rejects_unknown ON)
    if (program STREQUAL "ecflow_ui.x")
      set(rejects_unknown OFF)
    endif ()
    ecflow_add_test(
      TARGET
        u_program_options.${program}.${option}
      LABELS
        unit nightly fast
      COMMAND
        ${CMAKE_COMMAND}
      ARGS
        -DPROGRAM=$<TARGET_FILE:${program}>
        -DOPTION=${option}
        -DVERSION=${ecflow_VERSION}
        -DREJECTS_UNKNOWN=${rejects_unknown}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/TestProgramOptions.cmake
      CONDITION
        ENABLE_TESTS
    )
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
