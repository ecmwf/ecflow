# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# Give the Python and C++ test processes the same lock directory in CI.
# Keep any shared directory already provided by the runner.
if("$ENV{CI}" STREQUAL "true" AND NOT DEFINED ENV{ECF_PORT_LOCK_DIR})
  set(ENV{ECF_PORT_LOCK_DIR} "${CMAKE_CURRENT_LIST_DIR}/test-port-locks")
  file(MAKE_DIRECTORY "$ENV{ECF_PORT_LOCK_DIR}")
endif()
