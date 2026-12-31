# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

### ecFlow python bindings
#
# NOTES:
# 1/ Building multiple python3 versions not supported, since find_python(..) caches variables, Hack: clear cached variable.
#    https://gitlab.kitware.com/cmake/cmake/issues/19820
#
# 2/
# To see the python link line: Do python-config  --ldflags, i.e
#   > /usr/local/apps/python/2.7.8-01/bin/python-config  --ldflags
#   > -lpthread -ldl -lutil -lm -lpython2.7 -Xlinker -export-dynamic
#
# However on cct we get:
#   > /usr/local/apps/python/2.7.5-01/bin/python-config --ldflags
#   > -L/usr/local/apps/python/2.7.5-01/lib/python2.7/config -lpthread -ldl -lutil -lm -lpython2.7 -Xlinker -export-dynamic
#
# cct is correct as it has the "-L" but on other machines we rely on /usr/lib/libpython2.7.so.1.0 being there!
# lxop-test does not have /usr/lib/libpython2.7.so.1.0 so ecbuild fails
#
# For problems with the python build, please look in <build-dir>/ecbuild.log, typically non developmental python
# installs may not include python libs or includes
# For ubuntoo to install we need:
#    sudo apt-get install libpython-dev
#

# =============================================================================
# Configure __init__.py
#   - effectively defines the __version__ used for bindings
# =============================================================================
set(INIT_PY_IN "${CMAKE_CURRENT_SOURCE_DIR}/ecflow/__init__.py.in")
set(INIT_PY    "${CMAKE_CURRENT_BINARY_DIR}/ecflow/__init__.py")
configure_file(${INIT_PY_IN} ${INIT_PY} )


# =============================================================================
# Configure setup.py
#   - used locally for tests
# =============================================================================
set(SETUP_PY_IN "${CMAKE_CURRENT_SOURCE_DIR}/setup.py.in")
set(SETUP_PY    "${CMAKE_CURRENT_BINARY_DIR}/setup.py")
configure_file(${SETUP_PY_IN} ${SETUP_PY} )

# ==============================================================================
# source files (paths relative to dirs .../python3)
# ==============================================================================
set(srcs
  # Headers
  ../src/ecflow/python/ClientDoc.hpp
  ../src/ecflow/python/DefsDoc.hpp
  ../src/ecflow/python/Edit.hpp
  ../src/ecflow/python/ExportCollections.hpp
  ../src/ecflow/python/GlossaryDoc.hpp
  ../src/ecflow/python/NodeAttrDoc.hpp
  ../src/ecflow/python/NodeUtil.hpp
  ../src/ecflow/python/PermissionsUtil.hpp
  ../src/ecflow/python/PythonBinding.hpp
  ../src/ecflow/python/PythonUtil.hpp
  ../src/ecflow/python/Trigger.hpp
  # Sources
  ../src/ecflow/python/ClientDoc.cpp
  ../src/ecflow/python/DefsDoc.cpp
  ../src/ecflow/python/EcfExt.cpp
  ../src/ecflow/python/Edit.cpp
  ../src/ecflow/python/ExportClient.cpp
  ../src/ecflow/python/ExportCollections.cpp
  ../src/ecflow/python/ExportCore.cpp
  ../src/ecflow/python/ExportDefs.cpp
  ../src/ecflow/python/ExportNode.cpp
  ../src/ecflow/python/ExportNodeAttr.cpp
  ../src/ecflow/python/ExportSuiteAndFamily.cpp
  ../src/ecflow/python/ExportTask.cpp
  ../src/ecflow/python/GlossaryDoc.cpp
  ../src/ecflow/python/NodeAttrDoc.cpp
  ../src/ecflow/python/NodeUtil.cpp
  ../src/ecflow/python/PermissionsUtil.cpp
  ../src/ecflow/python/PythonUtil.cpp
  ../src/ecflow/python/Trigger.cpp
)

# =====================================================================
# tests
# =====================================================================
set(u_tests
  u_TestAttributeAddDelete
  u_TestAttributeAddDeleteError
  u_TestAttributeAddDeleteInTasks
  u_TestAutoAddExtern
  u_TestAviso
  u_TestCollection
  u_TestCopy
  u_TestCron
  u_TestCronConstructor
  u_TestDateTimeBehaviour
  u_TestDefs
  u_TestDefsCheck
  u_TestDefsConstructor
  u_TestDerivable
  u_TestDynamicObjects
  u_TestEcf
  u_TestError
  u_TestErrorCode
  u_TestExportClient
  u_TestExportCore
  u_TestExportDefs
  u_TestExportNode
  u_TestExportNodeAttr
  u_TestExportSuiteAndFamily
  u_TestExportTask
  u_TestExpression
  u_TestFind
  u_TestFlag
  u_TestGeneratedVariable
  u_TestGeneric
  u_TestGetAllTasks
  u_TestGetAttributes
  u_TestJobGeneration
  u_TestLate
  u_TestManual
  u_TestMeter
  u_TestMirror
  u_TestNode
  u_TestNodeAdd
  u_TestNodeAddInDefs
  u_TestNodeChaining
  u_TestNodeReplace
  u_TestParent
  u_TestParsingMultiStatement
  u_TestPermissions
  u_TestPersona
  u_TestPrint
  u_TestPythonBindings
  u_TestRemove
  u_TestRepeatAlter
  u_TestRepeatArithmetic
  u_TestRepeatDateTimeList
  u_TestRepeatEdgeCases
  u_TestSimulator
  u_TestSortAttributes
  u_TestTraversal
  u_TestTutorial
  u_TestUserManual
  u_TestWith
)

set(s_tests
  s_TestClientApi
  s_TestPermissionsAcceptance
  s_TestPermissionsClient
  s_TestPermissionsHarness
  s_TestPersona
  s_TestPythonChildApi
  s_TestServerPortReservation
  s_TestSslSetup
  s_TestUserNames
)

if (Python3_FOUND AND pybind11_FOUND)
  add_subdirectory( python3 )
endif()
