.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _build_from_source:

Build from source
*****************

Build Environment
=================

- Git

- Make or Ninja

- CMake

   - CMake 3.18+

- C++ Compiler

   - C++17 support is required
   - GNU GCC 8.5+ or Clang 14.0+

- ecbuild

   - ecbuild 3.11+

- Boost

   - Boost 1.66+, including the header files
   - mandatory components: program_options
   - components required only by older versions: system (before Boost 1.69),
     date_time (before Boost 1.73)

- Python 3 (optional)

   - Python 3.8+
   - required only by ecFlow :ref:`python_api`
   - must include development artifacts (i.e. include directory and library)

- Qt (optional)

   - Qt 5+ or Qt 6+
   - mandatory components: qtgui, qtwidgets, qtnetwork, qtsvg
   - optional components: qtcharts
   - required only by :ref:`ecflow_ui`.

- OpenSSL (optional)

- Aviso client library, ``libaviso_ffi`` (required by default; disable with ``ENABLE_AVISO=OFF``)

   - aviso-client 2.4.2+, using the prebuilt release archive of the C/C++ library (aviso-ffi), available
     for Linux (x86_64 and aarch64, glibc 2.28+) and macOS (arm64 and x86_64)
   - required only by the :term:`aviso` attribute, and linked only by the ecFlow server
   - located with the CMake variable ``AVISO_FFI_ROOT`` (see below); a Rust toolchain is not required

- Sphinx & Doxygen (optional)

   - required only when building ecFlow documentation

.. note::
   The installation procedure of the above dependencies is specific to each
   target platform, and beyond the scope of this user manual.

   In case the target platform is a Linux machine, the dependencies might be
   installed using the applicable package manager (e.g. ``yum``, ``dnf`` or
   ``apt``), and on Mac machines consider using Homebrew or conda-forge for
   package management. On an HPC environment, most likely there is an
   Environment Modules system that enables loading the necessary dependencies.

   Please refer to your intended target platform documentation for help.

Build using CMake
=================

**CMake** is a cross-platform free software program for managing the build
process of software using a compiler-independent method. The following sections
describe how CMake is used to build and install ecFlow.

Create a development directory
------------------------------

Create a new *development directory* as follows

.. code-block:: shell

   mkdir -p /path/to/development
   cd /path/to/development


Get the source code
-------------------

The ecFlow source code repository is available at `github <https://github.com/ecmwf/ecflow>`_.
Use Git to clone the source code repository as follows

.. code-block:: shell

   # using https
   git clone https://github.com/ecmwf/ecflow.git
   # using ssh
   git clone git@github.com:ecmwf/ecflow.git

.. warning::
   The cloned repository will have the default content i.e. the content of branch `develop`.

ecFlow source code release packages can also be found at
`releases <https://confluence.ecmwf.int/display/ECFLOW/Releases>`_.
Download the intended release package into the development directory,
and extract the source code as follows

.. code-block:: shell

   tar zxvf ecFlow-<version>-Source.tar.gz
   mv ecFlow-<version>-Source ecflow

Regardless of using Git to clone the repository, or downloading and extracting
the source code package, ecFlow source code should now be available at the
*source directory* (``/path/to/development/ecflow``).

.. note::

   The ecFlow build depends also on `*ecbuild* <https://github.com/ecmwf/ecbuild>`_.

   While *ecbuild* can be installed in the system, the easiest way to setup
   the development environment is usually to use Git to clone the *ecbuild*
   repository, and checkout the latest source code version, as follows

   .. code-block:: shell

      # using https
      git clone https://github.com/ecmwf/ecbuild.git
      # using ssh
      git clone git@github.com:ecmwf/ecbuild.git

      # checkout ecbuild 3.4.0 or later
      cd ecbuild
      git checkout -b use_for_ecflow tags/3.4.0
      cd ..

Configure ecFlow
----------------

CMake examines the development environment configuration to find the location
of required software tools and libraries, and produces the build scripts to
compile and install ecFlow. This step is called project configuration.

The ecFlow build is configured *out-of-source*, meaning that the build scripts
are generated in a separate directory from the source code.

To configure ecFlow, using the default configuration, run the following
commands inside the *source directory* (``/path/to/development/ecflow``).
The directory that stores the generated build scripts is usually called
*build directory* (``/path/to/development/ecflow/build``).

.. code-block:: shell

   # store the build scripts in the ``build`` directory
   cmake -B build -S .

The following table shows an overview of useful CMake options.

.. list-table::
   :header-rows: 1

   * - CMake Option
     - Description
     - Default Value
   * - CMAKE_INSTALL_PREFIX
     - install location for ecFlow
     - /usr/local/ecflow
   * - CMAKE_BUILD_TYPE
     - supported compilation types: Debug, RelWithDebInfo, Release
     - Release
   * - CMAKE_CXX_COMPILER
     - location of the C++ compiler to use
     -
   * - CMAKE_CXX_FLAGS
     - custom C++ compiler flags
     -
   * - ENABLE_SERVER
     - build the ecFlow server
     - ON
   * - ENABLE_PYTHON
     - enable ecFlow Python interface
     - ON
   * - ENABLE_UI
     - enable ecFlowUI
     - ON
   * - ENABLE_HTTP
     - enable ecFlow REST API
     - ON
   * - ENABLE_UDP
     - enable ecFlow UDP API
     - ON
   * - ENABLE_AVISO
     - enable the :term:`aviso` attribute notifications in the ecFlow server; the configuration fails when the
       Aviso client library is not found. When disabled, a node with an aviso attribute remains queued, with the
       flag ``remote_error`` set
     - ON
   * - AVISO_FFI_ROOT
     - location of the Aviso client library, i.e. the directory of an unpacked aviso-ffi release (containing
       ``include/aviso_ffi/`` and ``lib/``); can also be given as an environment variable
     -
   * - ENABLE_STATIC_AVISO_LIBS
     - allow using the static or the shared Aviso client library (shared is used by default); the static library
       is linked into the ecFlow server, which then does not depend on the shared library at run time
     - OFF
   * - CMAKE_PREFIX_PATH
     - use to provide a path to dependent libraries that are installed in non-system locations.For example, if you have installed Qt in a non-system location, you should set the path in this variable.
     -
   * - ENABLE_TESTS
     - enable unit tests
     - ON
   * - ENABLE_ALL_TESTS
     - enable additional performance, migration, memory leak, and regression tests
     - OFF
   * - ENABLE_SSL
     - enable encrypted communication between server and client -- see: :ref:`open_ssl` for more details
     - ON
   * - BOOST_ROOT
     - location of Boost library
     -
   * - ENABLE_STATIC_BOOST_LIBS
     - allow using static or dynamic Boost libraries (static are used by default)
     - ON
   * - ECFLOW_GIT_COMMIT
     - git commit hash (at least 12 characters) to report as ``git(...)`` in the version description, instead of
       the commit of the source tree; useful when building from a release tarball, which carries no git history.
       When not set, the commit of the source tree is used, or ``none`` when no git repository is found
     -

CMake generates Unix Makefiles by default, but Ninja build files can also be used.
To generate Ninja build files, consider the following example command.

.. code-block:: shell

   cmake -G Ninja -B build -S .

To disable specific ecFlow components, such as ecFlow Python and ecFlow UI,
consider the following example command.

.. code-block:: shell

   cmake -B build -S . -DENABLE_PYTHON=OFF -DENABLE_UI=OFF

To configure a specific ecFlow install directory, consider the following example command.

.. code-block:: shell

   cmake -B build -S . -DCMAKE_INSTALL_PREFIX=/path/to/install/ecflow

To configure the use of a custom compiler, consider the following example command.

.. code-block:: shell

   cmake -B build -S . -DCMAKE_CXX_COMPILER=/path/to/custom/compiler

To configure the use of custom compiler flags, consider the following example command.

.. code-block:: shell

   cmake -B build -S . -DCMAKE_CXX_FLAGS="-Wno-deprecated-declarations"

To configure the use of 3rd party libraries installed in custom locations,
consider the following example command.

.. code-block:: shell

   cmake -B build -S . \
         -DBOOST_ROOT=/path/to/boost \
         -DPython3_EXECUTABLE=/path/to/python/bin/python3 \
         -DCMAKE_PREFIX_PATH=/path/to/qt/lib/cmake

.. warning::

   When experiencing issues related to the location of 3rd party dependencies
   during project configuration, consider deleting the build directory and
   restart the configuration process again.

   This is sometimes necessary because CMake caches configuration information,
   and re-uses it unless the build directory is deleted.


Build ecFlow
------------

Once successfully configured, ecFlow is built using the following command
(the ``-j`` option allows to run multiple compilation tasks in parallel).

.. code-block:: shell

   cmake --build build -j 8

To build a specific artifact, such as ``ecflow_client``, consider the following command.

.. code-block:: shell

   cmake --build build -j 8 --target ecflow_client


(Optional) Test ecFlow
----------------------

Once successfully built, ecFlow tests are executed using the following command.

.. code-block:: shell

   ctest --test-dir build

.. note::

   Each test that starts a server reserves the port of the server with a lock
   file, ``<port>.lock``. By default, the lock files are created in the directory
   ``/var/tmp/ecflow-test-port-locks-<uid>``, where ``<uid>`` is the numeric
   identifier of the user.

   - The directory is shared by all the builds of the same user on the machine, so
     that tests running at the same time do not use the same port.
   - The environment variable ``ECF_PORT_LOCK_DIR`` selects another directory,
     given by its absolute path. The directory must already exist and be writable;
     otherwise, some tests never end.
   - A test that is killed can leave its lock file behind, and the next tests then
     skip that port. Such files can be deleted when no test of any build is
     running.


Install ecFlow
--------------

Finally, to install ecFlow use the following command.

.. code-block:: shell

   cmake --build build --target install

.. warning::

   Don't forget to define the installation directory using ``CMAKE_INSTALL_PREFIX``,
   during the `Configure ecFlow`_ step.

The default ecFlow installation step deploys the Python API under the directory
defined by ``CMAKE_INSTALL_PREFIX``. To install the Python API at a different
location, use the following commands.

.. code-block:: shell

   cd /path/to/development/ecflow/build  # change to the build directory

   cmake -DCMAKE_INSTALL_PREFIX=/path/to/ecflow/python \
         -DCOMPONENT=python \
         -P cmake_install.cmake

.. note::

   To use the ecFlow :ref:`python_api` you need to update ``PYTHONPATH``.

   .. code-block:: shell

      export PYTHONPATH=$PYTHONPATH:<prefix>/lib/python<version>/site-packages/ecflow
      # where <prefix> is the custom location defined by CMAKE_INSTALL_PREFIX,
      # or the default location /usr/local/ecflow in case no custom location is defined

      # in the example, use the following
      export PYTHONPATH=$PYTHONPATH:/path/to/ecflow/python/lib/python<version>/site-packages/ecflow

Build the Rust API
==================

The ecFlow :ref:`rust_api` is not part of the CMake build. It is built by Cargo from the ``rust`` directory of
the repository, which builds the ecFlow client library itself with the `Build Environment`_ above:

.. code-block:: shell

   cd /path/to/development/ecflow/rust

   BOOST_ROOT=/path/to/boost cargo build

See the :ref:`Rust API <rust_api>` for the build options and how to use the crate from another project.
