# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# The tests of ecFlowUI use Qt Test, of the Qt version that ecFlowUI is built with
if (Qt6_FOUND)
  find_package(Qt6 QUIET COMPONENTS Test)
  set(viewer_qt_test Qt6::Test)
else ()
  find_package(Qt5 QUIET COMPONENTS Test)
  set(viewer_qt_test Qt5::Test)
endif ()
set(viewer_has_qt_test OFF)
if (TARGET ${viewer_qt_test})
  set(viewer_has_qt_test ON)
elseif (ENABLE_TESTS)
  ecbuild_warn("Qt Test (${viewer_qt_test}) not found: the tests of ecFlowUI (u_ui) are not built")
endif ()

ecflow_add_test(
  TARGET
    u_ui
  LABELS
    unit nightly fast
  SOURCES
    TestMain.cpp
    TestAttributes.cpp
    TestMenuConfiguration.hpp
    TestMenus.cpp
    TestPersona.cpp
    TestRouting.cpp
    TestSuites.cpp
  LIBS
    ecflow_ui_objects
    ${viewer_qt_test}
  DEFINITIONS
    ECF_TEST_UI_MENUS="${PROJECT_SOURCE_DIR}/share/ecflow/etc/ecflowview_menus.json"
    ECF_TEST_UI_MAIN_WINDOW="${PROJECT_SOURCE_DIR}/Viewer/ecflowUI/src/MainWindow.ui"
    ECF_TEST_UI_VIEW_CONF="${PROJECT_SOURCE_DIR}/share/ecflow/etc/ecflowview_view_conf.json"
    ECF_TEST_UI_QUERY_CONF="${PROJECT_SOURCE_DIR}/share/ecflow/etc/ecflowview_query_conf.json"
    ECF_TEST_UI_HIGHLIGHTER="${PROJECT_SOURCE_DIR}/share/ecflow/etc/ecflowview_highlighter.json"
  ENVIRONMENT
    # No display is needed
    QT_QPA_PLATFORM=offscreen
  CONDITION
    ENABLE_TESTS AND viewer_has_qt_test
  FORMAT
)
if (TARGET u_ui)
  set_target_properties(u_ui PROPERTIES AUTOMOC ON)
endif ()
