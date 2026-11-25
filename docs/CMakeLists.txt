# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

#
# Setup Sphinx
#

ecbuild_info("Locating Sphinx")

find_package(Sphinx REQUIRED)

if(EXISTS ${SPHINX_EXECUTABLE})
  ecbuild_info("Sphinx found at ${SPHINX_EXECUTABLE}")
else()
  ecbuild_fatal_error("Sphinx executable not present at ${SPHINX_EXECUTABLE}")
endif()

#
# Validate the ecFlow CLI help manifest
#
# This is the single source of ecflow_client CLI help metadata, eventually consumed
# both by the C++ client (embedded at build time) and by this documentation build.
# Validation fails fast on an invalid manifest, before Sphinx or the (future)
# manifest-driven build.py consume it.
#

add_custom_command(
  OUTPUT validate_ecflow_client_help_manifest
  COMMAND
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/client_api/validate_help_manifest.py
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/client_api
  USES_TERMINAL
  DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/help.json
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/help.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/validate_help_manifest.py
)
add_custom_target(ecflow_client_help_validate DEPENDS validate_ecflow_client_help_manifest)

#
# Check that every keyword of the definition file parser is documented, and the references of the Persona
#
# Each keyword needs a production in the grammar of the definition file format and a term in the glossary; the
# references of the Persona state the minimum client version and the restriction to Linux. The tests of the check run
# first. The reference of --persona is generated, hence the check runs after the reference pages of the client.
#

# Run on every build of the documentation, being cheap: the reference of --persona is generated, and a stamp would not
# follow the regeneration of the pages it checks
add_custom_target(ecflow_definition_keywords_check
  COMMAND
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_check_definition_keywords.py
  COMMAND
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_definition_keywords.py ${PROJECT_SOURCE_DIR}
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  USES_TERMINAL
)
add_dependencies(ecflow_definition_keywords_check ecflow_client_docs)

#
# (Re-)generate ecFlow CLI documentation
#

file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/client_api/api)
add_custom_command(
  OUTPUT generate_ecflow_client_docs
  COMMAND
    ${CMAKE_COMMAND} -E rm -rf ${CMAKE_CURRENT_SOURCE_DIR}/client_api/api/*
  COMMAND
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/build.py
  COMMAND
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/update_internal.py
  COMMAND
    ${CMAKE_COMMAND} -E copy_directory
      ${CMAKE_CURRENT_BINARY_DIR}/client_api/api
      ${CMAKE_CURRENT_SOURCE_DIR}/client_api/api
  COMMAND
    ${CMAKE_COMMAND} -E copy
      ${CMAKE_CURRENT_BINARY_DIR}/client_api/index.rst
      ${CMAKE_CURRENT_SOURCE_DIR}/client_api
  COMMAND
    ${CMAKE_COMMAND} -E copy
      ${CMAKE_CURRENT_BINARY_DIR}/client_api/cli_commands.rst
      ${CMAKE_CURRENT_SOURCE_DIR}/client_api
  COMMAND
    ${CMAKE_COMMAND} -E copy
      ${CMAKE_CURRENT_BINARY_DIR}/client_api/cli_options.rst
      ${CMAKE_CURRENT_SOURCE_DIR}/client_api
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/client_api
  USES_TERMINAL
  DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/build.py
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/update_internal.py
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/command_internals.rst
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/help.json
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/help.schema.json
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/validate_help_manifest.py
)
add_custom_target(ecflow_client_docs DEPENDS generate_ecflow_client_docs ecflow_client_help_validate)


#
# (Re-)generate ecFlow Python documentation
#

file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/python_api/reference)
add_custom_command(
  OUTPUT generate_ecflow_python_docs
  COMMAND
    #
    # Clear the reference source directory to avoid stale files
    #
    ${CMAKE_COMMAND} -E rm -rf ${CMAKE_CURRENT_SOURCE_DIR}/python_api/reference/*
  COMMAND
    #
    # Clear the reference binary directory to avoid stale files
    #
    ${CMAKE_COMMAND} -E rm -rf ${CMAKE_CURRENT_BINARY_DIR}/python_api/reference/*
  COMMAND
    #
    # Generate the Python API documentation
    #
    #  * The API documentation is based on the docstrings in the Python module,
    #    extracted by introspection using the extract_api.py script
    #  * The API documentation .../python_api/reference/*.rst files are created in the binary directory
    #
    ${CMAKE_COMMAND} -E env "PYTHONPATH=${ECFLOW_PYTHONPATH}"
        ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/python_api/extract_api.py
  COMMAND
    #
    # Copy the categories list to the binary directory, to be used by python_api.py script
    #
    ${CMAKE_COMMAND} -E copy
        ${CMAKE_CURRENT_SOURCE_DIR}/python_api/categories.yaml
        ${CMAKE_CURRENT_BINARY_DIR}/python_api
  COMMAND
    #
    # Generate the Python API Reference index file, based on the reference files list
    #
    #  * The .../python_api/python_api.rst file is created in the binary directory
    #
    ${CMAKE_CURRENT_SOURCE_DIR}/python_api/python_api.py
  COMMAND
    #
    #  Copy the Python API Reference index file to the source directory
    #
    ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/python_api/python_api.rst ${CMAKE_CURRENT_SOURCE_DIR}/python_api
  COMMAND
    #
    #  Copy the API documentation .../python_api/reference/*.rst files to the source directory
    #
    ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/python_api/reference/* ${CMAKE_CURRENT_SOURCE_DIR}/python_api/reference/
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/python_api
  USES_TERMINAL
  DEPENDS ecflow3
)
add_custom_target(ecflow_python_docs DEPENDS generate_ecflow_python_docs)

#
# (Re-)generate ecFlow Rust documentation
#

file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/rust_api)
add_custom_command(
  OUTPUT generate_ecflow_rust_docs
  COMMAND
    #
    # Generate the Rust API documentation
    #
    #  * The API documentation is based on the documentation comments in the sources of the ecflow crate,
    #    extracted by the extract_api.py script
    #  * The API documentation .../rust_api/reference.inc file is created in the binary directory
    #
    ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/rust_api/extract_api.py
  COMMAND
    #
    #  Copy the API documentation .../rust_api/reference.inc file to the source directory
    #
    ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/rust_api/reference.inc ${CMAKE_CURRENT_SOURCE_DIR}/rust_api
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/rust_api
  USES_TERMINAL
)
add_custom_target(ecflow_rust_docs DEPENDS generate_ecflow_rust_docs)

# The extraction of the Rust API reference, tested apart from the documentation build, which does not check its output
ecflow_add_test(
  TARGET
    docs_rust_extract_api
  CONDITION
    HAVE_TESTS
  LABELS
    unit python nightly fast
  TYPE PYTHON
  ARGS
    -m pytest ${CMAKE_CURRENT_SOURCE_DIR}/rust_api/test_extract_api.py -v -p no:cacheprovider
)

#
# Build ecFlow documentation
#

add_custom_command(
  OUTPUT generate_ecflow_docs
  COMMAND
    ${CMAKE_COMMAND} -E env "PYTHONPATH=${ECFLOW_PYTHONPATH}"
      ${SPHINX_EXECUTABLE} -M html
          ${CMAKE_CURRENT_SOURCE_DIR}
          ${CMAKE_CURRENT_BINARY_DIR}/_build
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  USES_TERMINAL
  DEPENDS
    ecflow_client_docs
    ecflow_python_docs
    ecflow_rust_docs
    ecflow_definition_keywords_check
    ${CMAKE_CURRENT_SOURCE_DIR}/client_api/command_internals.rst
)
add_custom_target(ecflow_docs DEPENDS generate_ecflow_docs)
