.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _udp_api:

UDP API
*******

.. caution::
  ecFlow's UDP server is experimental, actively under implementation, and its details are subject to change.
  The documentation reflects the current implementation status.

Compilation
===========

ecFlow UDP API provides a lightweight (and low level) proxy to interact with ecFlow server.
The build of ecFlow UDP server can be enabled (ON) or disabled (OFF) using cmake option:

.. code::

    -DENABLE_UDP=ON

When the ecFlow UDP server is enabled, the build produces the following additional executables:

- **ecflow_udp**, the actual ecFlow UDP server
- **ecflow_udp_client**, an ecFlow UDP client capable of sending a text payload to the UDP server

Both print their version with option ``--version``, and their options with ``--help``.

When launched, the server will by default listen to port 8080. This can be changed with command line option ``-p``,
``--port``, or with environment variable ``ECF_UDP_PORT``:

- The accepted ports are 1024 to 49151, written as decimal digits only.
- On a normal start with any other value, including 0, the server prints a diagnostic to the standard error, and exits
  with status 1.
- With ``--help`` and ``--version``, the number given to ``--port`` and the value of ``ECF_UDP_PORT`` are ignored.
- With ``--port``, the value of ``ECF_UDP_PORT`` is not checked.

The server also exits with status 1 when the port cannot be bound, for example because it is in use.

The option ``--verbose`` can be used to enable logging output.

.. Important::

    The communication between the ecFlow UDP server and the ecFlow server is done in clear text. At the moment,
    no encryption is applied to the exchanged information.

Starting ecFlow UDP server
==========================

The ecFlow UDP server is started with the following command:

.. code-block:: shell

  ecflow_udp --verbose [--port <ecflow-udp-port>]

By default the ecFlow UDP server expects ecFlow server to be available at localhost:3141. This can be changed by
customizing the environment variables ``ECF_HOST`` and ``ECF_PORT`` before starting the ecFlow UDP server, or by
using the CLI options ``--ecflow_host`` and ``--ecflow_port`` (n.b. the CLI options override the environment variables).

Command Line Options and Environment Variables
==============================================

ecFlow UDP options can be controlled either with command line options or with environment variables.
All environment variables with "UDP" are new.


.. list-table::
   :header-rows: 1

   * - Command line option
     - Environment variable
     - Default Value
     - Description
   * - --http
     -
     - false
     - Use HTTP to contact the ecFlow server
   * - --ecflow_host
     - ECF_HOST
     - localhost
     - ecFlow server hostname
   * - --ecflow_port
     - ECF_PORT
     - 3141
     - ecFlow server port
   * - --port,-p
     - ECF_UDP_PORT
     - 8080
     - ecFlow UDP port: a value from 1024 to 49151
   * - --verbose
     - ECF_UDP_VERBOSE
     - false
     - Enable verbose mode
   * - --version,-v
     -
     - false
     - Display version information

Authentication
==============

ecFlow UDP forwards basic authentication information, as part of the request, to the ecFlow server
where the authentication takes place considering the available mechanisms (e.g whitelist files,
password based authentication).

On a server using :ref:`Permissions attributes <permissions_attribute>`:

- the task requests (with the headers ``task_rid``, ``task_password`` and ``task_try_no``) are not subject to the
  roles of users, as for every task request (see :ref:`permissions_attribute_modes`);
- the user requests (with the headers ``user_name`` and ``user_password``: ``alter_meter``, ``alter_label`` and
  ``alter_event``) are forwarded as ``ecflow_client --alter change``, and require the role ``w`` at the node (see
  :ref:`permissions_attribute_commands`).


ecFlow UDP Requests
===================

The current implementation of ecFlow UDP allows the following task requests:

- update the value of a meter
- update the value of a label
- set/clear an event

Each of the operations can be triggered be sending a JSON-formatted request to ecFlow UDP server.
The following sections present the description of the request format.

Update meter value
------------------

.. code:: json

    {
        "method": "put",
        "version": "1",
        "header": {
            "task_rid": "<task-remote-identifier>",
            "task_password": "<task-password>",
            "task_try_no": "<task-try-number>"
        },
        "payload": {
            "command": "meter",
            "path": "</path/to/task>",
            "name": "<meter-name>",
            "value": "<new-meter-value>"
        }
    }

Update label value
------------------

.. code:: json

    {
        "method": "put",
        "version": "1",
        "header": {
            "task_rid": "<task-remote-identifier>",
            "task_password": "<task-password>",
            "task_try_no": "<task-try-number>"
        },
        "payload": {
            "command": "label",
            "path": "</path/to/task>",
            "name": "<label-name>",
            "value": "<new-label-value>"
        }
    }

Set/clear event value
---------------------

.. code:: json

    {
        "method": "put",
        "version": "1",
        "header": {
            "task_rid": "<task-remote-identifier>",
            "task_password": "<task-password>",
            "task_try_no": "<task-try-number>"
        },
        "payload": {
            "command": "event",
            "path": "</path/to/task>",
            "name": "<event-name>",
            "value": "<new-event-value>" // the value is either 1 to set or 0 to clear the event
        }
    }
