# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

set(test_srcs
  # Headers
  test/MirrorTestHelper.hpp
  test/MyDefsFixture.hpp
  # Sources
  test/TestAdd.cpp
  test/TestAlias.cpp
  test/TestArchivedNodes.cpp
  test/TestAssignmentOperator.cpp
  test/TestAvisoAttr.cpp
  test/TestChangeMgrSingleton.cpp
  test/TestClientSuiteMgr.cpp
  test/TestCopyConstructor.cpp
  test/TestDefStatus.cpp
  test/TestDefs.cpp
  test/TestEffectivePermissions.cpp
  test/TestEcfFile.cpp
  test/TestEcfFileLocator.cpp
  test/TestEnviromentSubstitution.cpp
  test/TestExprASTRendering.cpp
  test/TestExprParser.cpp
  test/TestExprRepeatDateArithmetic.cpp
  test/TestExprRepeatDateListArithmetic.cpp
  test/TestFindAbsNodePath.cpp
  test/TestFlag.cpp
  test/TestHistoryParser.cpp
  test/TestInLimit.cpp
  test/TestJobCreator.cpp
  test/TestJobProfiler.cpp
  test/TestLimit.cpp
  test/TestMigration.cpp
  test/TestMirrorAttr.cpp
  test/TestMissNextTimeSlot.cpp
  test/TestMovePeer.cpp
  test/TestNodeAlgorithms.cpp
  test/TestNodeBeginRequeue.cpp
  test/TestNodeChangeRepeat.cpp
  test/TestNodeGeneratedVariables.cpp
  test/TestNodeRepeat.cpp
  test/TestNodePathAlgorithms.cpp
  test/TestNodeState.cpp
  test/TestNode_main.cpp # test entry point
  test/TestOperations.cpp
  test/TestOrder.cpp
  test/TestPermissionsAttr.cpp
  test/TestPermissionsChange.cpp
  test/TestPermissionsRestore.cpp
  test/TestServerPermissions.cpp
  test/TestPersistence.cpp
  test/TestPersona.cpp
  test/TestPersonaResolution.cpp
  test/TestPreProcessing.cpp
  test/TestRepeatWithTimeDependencies.cpp
  test/TestReplace.cpp
  test/TestSetState.cpp
  test/TestSpecificIssues.cpp
  test/TestSpawnAsPersona.cpp
  test/TestSystem.cpp
  test/TestSystemDescriptors.cpp
  test/TestSystemLogCommands.cpp
  test/TestTaskScriptGenerator.cpp
  test/TestTimeDependencies.cpp
  test/TestTimeSeriesAcrossMidnight.cpp
  test/TestVariableGeneration.cpp
  test/TestVariableInheritance.cpp
  test/TestVariableSubstitution.cpp
  test/TestVariableSubstitutionDefs.cpp
  test/TestVisibility.cpp
  test/TestZombies.cpp
)

ecflow_add_test(
  TARGET
    u_node
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  LIBS
    ecflow_all
    test_scaffold
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  TEST_DEPENDS
    u_attributes
  CONDITION
    ENABLE_TESTS
  FORMAT
)


set(test_srcs
  # Headers
  test/parser/PersistHelper.hpp
  test/parser/TemporaryFile.hpp
  # Sources
  test/parser/PersistHelper.cpp
  test/parser/TemporaryFile.cpp
  test/parser/TestAutoAddExterns.cpp
  test/parser/TestAvisoAttr.cpp
  test/parser/TestDefsStructurePersistAndReload.cpp
  test/parser/TestLabelParsing.cpp
  test/parser/TestMementoPersistAndReload.cpp
  test/parser/TestMigration.cpp
  test/parser/TestMirrorAttr.cpp
  test/parser/TestMultiStatementParsing.cpp
  test/parser/TestParser.cpp
  test/parser/TestParser_main.cpp # test entry point
  test/parser/TestPersonaParsing.cpp
  test/parser/TestPersonaPersistence.cpp
  test/parser/TestPersonaReference.cpp
  test/parser/TestRepeatPersistence.cpp
  test/parser/TestVariableParsing.cpp
)
ecflow_add_test(
  TARGET
    u_parser
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  INCLUDES
    test
    test/parser
  LIBS
    ecflow_all
    test_scaffold
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  TEST_DEPENDS
    u_node
  CONDITION
    ENABLE_TESTS
  FORMAT
)


set(test_srcs
  # Sources
  test/expressions/TestExpressionsConformance.cpp
  test/expressions/TestExpressionsGoldenCorpus.cpp
  test/expressions/TestExpressions_main.cpp # test entry point
)
ecflow_add_test(
  TARGET
    u_expressions
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  LIBS
    ecflow_all
    test_scaffold
    nlohmann::json
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  TEST_DEPENDS
    u_node
  CONDITION
    ENABLE_TESTS
  FORMAT
)


set(test_srcs
  # Sources
  test/expressions/TestExpressionsParser.cpp
  test/expressions/TestExpressionsParser_main.cpp # test entry point
)
ecflow_add_test(
  TARGET
    u_expressions_parser
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  LIBS
    ecflow_all
    test_scaffold
    nlohmann::json
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  TEST_DEPENDS
    u_node
  CONDITION
    ENABLE_TESTS
  FORMAT
)


set(test_srcs
  # Headers
  test/expressions/ExpressionsDifferential.hpp
  test/expressions/ExpressionsQuirks.hpp
  # Sources
  test/expressions/ExpressionsDifferential.cpp
  test/expressions/ExpressionsQuirks.cpp
  test/expressions/TestExpressionsDifferential.cpp
  test/expressions/TestExpressionsQuirks.cpp
  test/expressions/TestExpressionsDifferential_main.cpp # test entry point
)
ecflow_add_test(
  TARGET
    u_expressions_differential
  LABELS
    unit nightly fast
  SOURCES
    ${test_srcs}
  LIBS
    ecflow_all
    test_scaffold
    nlohmann::json
    Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
  TEST_DEPENDS
    u_node
  CONDITION
    ENABLE_TESTS
  FORMAT
)


if (ENABLE_ALL_TESTS)
  ecflow_add_test(
    TARGET
      p_expressions_differential
    LABELS
      performance
    ARGS
      --corpus ${CMAKE_CURRENT_SOURCE_DIR}/test/expressions/data/corpus.json
    SOURCES
      test/expressions/ExpressionsDifferential.hpp
      test/expressions/ExpressionsQuirks.hpp
      test/expressions/ExpressionsDifferential.cpp
      test/expressions/ExpressionsDifferentialRunner.cpp
      test/expressions/ExpressionsQuirks.cpp
    LIBS
      ecflow_all
      nlohmann::json
    CONDITION
      ENABLE_TESTS
    FORMAT
  )


  set(test_srcs
    test/TestSingleExprParse.cpp
    test/TestSingleExprParse_main.cpp # test entry point
  )

  ecflow_add_test(
    TARGET
      u_node_single
    LABELS
      unit nightly fast
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    TEST_DEPENDS
      u_anattr
    CONDITION
      ENABLE_TESTS
    FORMAT
  )


  ecflow_add_test(
    TARGET
      p_expressions_parser_benchmark
    LABELS
      performance
    ARGS
      --data-dir ${CMAKE_CURRENT_SOURCE_DIR}/test/expressions/data/scratch/checkpoints
    SOURCES
      test/expressions/ExpressionsParserBenchmark.cpp
    LIBS
      ecflow_all
      nlohmann::json
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

  ecflow_add_test(
    TARGET
      p_defs_check_benchmark
    LABELS
      performance
    ARGS
      --data-dir ${CMAKE_CURRENT_SOURCE_DIR}/test/expressions/data/scratch/checkpoints
    SOURCES
      test/expressions/DefsCheckBenchmark.cpp
    LIBS
      ecflow_all
      nlohmann::json
    CONDITION
      ENABLE_TESTS
    FORMAT
  )


  set(test_srcs
    # Headers
    test/parser/PersistHelper.hpp
    test/parser/TemporaryFile.hpp
    # Sources
    test/parser/PersistHelper.cpp
    test/parser/TemporaryFile.cpp
    test/parser/TestParserPerformance_main.cpp # test entry point
    test/parser/TestSingleDefsFile.cpp
  )

  ecflow_add_test(
    TARGET
      p_parser
    LABELS
      performance nightly fast
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    CONDITION
      ENABLE_TESTS
    FORMAT
  )


  set(test_srcs
    # Headers
    test/parser/PersistHelper.hpp
    test/parser/TemporaryFile.hpp
    # Sources
    test/parser/ParseTimer.cpp
    test/parser/PersistHelper.cpp
    test/parser/TemporaryFile.cpp
  )

  # The following is not technically a test (as it makes no checks),
  # but a tool to measure the time it takes to parse 'mega.def' file
  ecflow_add_test(
    TARGET
      p_parser_timer
    LABELS
      performance nightly fast
    ARGS
      ${CMAKE_CURRENT_SOURCE_DIR}/test/parser/data/single_defs/mega.def
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      Boost::boost # Boost header-only libraries must be available
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

  # The following is not technically a test (as it makes no checks),
  # but a tool to parse 'mega.def' file
  set(test_srcs
    test/parser/ParseOnly.cpp
  )
  ecflow_add_test(
    TARGET
      p_parser_only
    LABELS
      performance nightly fast
    ARGS
      ${CMAKE_CURRENT_SOURCE_DIR}/test/parser/data/single_defs/mega.def
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    CONDITION
      ENABLE_TESTS
    FORMAT
  )

endif()

# The time taken to close the descriptors inherited by a spawned job, with a large limit on open files
if (ENABLE_ALL_TESTS)
  set(test_srcs
    # Sources
    test/TestSystemDescriptorsPerformance.cpp
    test/TestSystemDescriptorsPerformance_main.cpp # test entry point
  )

  ecflow_add_test(
    TARGET
      p_system_descriptors
    LABELS
      performance nightly fast
    SOURCES
      ${test_srcs}
    LIBS
      ecflow_all
      test_scaffold
      Boost::boost # Boost header-only libraries must be available (namely unit_test_framework)
    CONDITION
      ENABLE_TESTS
    FORMAT
  )
endif()
