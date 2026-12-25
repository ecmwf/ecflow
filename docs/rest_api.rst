.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _rest_api:

REST API
********

..
   This reStructured Text file uses the following convention:
     # with overline, for parts
     * with overline, for chapters
     = for sections
     - for subsections
     ^ for subsubsections
     " for paragraphs

.. caution::
  ecFlow's REST API is experimental, and its details are subject to change. The documentation reflects its current operation.

Error responses
===============

Errors raised by a matched REST endpoint have a JSON body with ``code``
(the HTTP status), ``message`` (the existing diagnostic), ``path`` and
``method``. A nonempty request body is also returned as ``body``. An unmatched
route instead returns ``path`` and ``status``. The optional integer
``error_code`` appears only
when an ecFlow server reply supplied a machine-readable classification; it is
not an HTTP status. A value of 0 means an unclassified server failure, not
success. Unknown numeric values are preserved. Router-local and transport
failures omit ``error_code``.

A request whose credentials the ecFlow server rejects (an unknown user, or a
wrong password) is answered with HTTP 401, as is a request without the
credentials that its method requires.

A confirmed missing server file uses ``error_code`` 1 (``FILE_UNAVAILABLE``)
and HTTP 404. ``EMPTY_CONTENT`` (2) is available to ecFlow clients but no
current REST route requests manuals.
Other HTTP 404 responses, including an unknown REST route or node, do not
necessarily mean a file is missing. The node-output response still treats
missing kill and status output as optional and returns an empty string for
``kill_output`` or ``status_output`` respectively.

Compilation
===========

ecFlow REST API is implemented using an HTTP server. The HTTP server
compilation is enabled by default, and can be enabled (ON) or disabled (OFF) using CMake option:

.. code:: text

  -DENABLE_HTTP=ON

The compilation result is an executable called **ecflow_http**.

By default, the ecFlow HTTP server is built with support for compression (i.e. allows :code:`Accept-Encoding: gzip`
as header in the request), based on the following CMake option:

.. code:: text

  -DENABLE_HTTP_COMPRESSION=ON

To disable compression set the :code:`ENABLE_HTTP_COMPRESSION` to :code:`OFF`. Notice that compression support
requires the presence of *zlib* -- if this dependency is not available the CMake project configuration step will fail.

When launched, the server will by default listen to port 8080. This can
be changed with command line option ``-p``, ``--port``, or with environment
variable ``ECF_RESTAPI_PORT``:

-  The accepted ports are 80, 443 and 1024 to 49151, written as decimal digits only.
-  On a normal start with any other value, including 0, the server prints a
   diagnostic to the standard error, and exits with status 1.
-  With ``--help`` and ``--version``, the number given to ``--port`` and the
   value of ``ECF_RESTAPI_PORT`` are ignored.
-  With ``--port``, the value of ``ECF_RESTAPI_PORT`` is not checked.

Using option ``-v``,
``--verbose`` will increase the logging output of the server.

If ecFlow is compiled with openssl (``-DENABLE_SSL=ON``), the server will
automatically try to start in secure mode (SSL). This can be turned off
with option ``--no_ssl``.

.. note::

    Use HTTPS when changing workflow state or sending credentials to the REST service.
    See :ref:`rest_api_shutdown` for the service shutdown route.

When running in SSL mode, the server searches for **server.crt** and
**server.key** in **$HOME/.ecflowrc/ssl**. For more details see :ref:`this page <open_ssl>`.

Default interval to check any changes from ecFlow server is 10 seconds.
This can be changed with option ``--polling_interval``.

Starting the REST API
=====================

The HTTP server is started as so:

.. code-block:: shell

  ecflow_http --verbose

By default the HTTP server expects ecFlow server to be found from
location localhost:3141. This can be changed by setting environment
variables ``ECF_HOST`` and ``ECF_PORT`` before starting the HTTP server.

.. _rest_api_shutdown:

Stopping the standalone REST service
====================================

``GET /v1/shutdown`` stops the standalone ``ecflow_http`` process. It does
not stop the backend ``ecflow_server`` or halt its scheduling.

The route is available over HTTP or HTTPS and does not require
credentials or an administrative role. It is subject to the same
:ref:`Permissions refusal <rest_api_permissions>` as other routes.

The signals ``SIGTERM`` and ``SIGINT`` also stop the service, as the
shutdown route does:

-  Once the service listens, it stops accepting connections, completes
   the requests in progress, and exits with status 0. A repeated signal
   does not end it sooner: only ``SIGKILL`` ends it before the requests
   in progress complete.
-  Before the service listens (for example, while it waits for its
   ``ecflow_server``), the signal ends the service at once.
   As the first process of a container (process id 1), the service
   ignores the signal until it listens, since the system then applies
   no default action; ``docker run --init`` avoids this.
-  A signal ignored when the service starts, as for a background job of
   a shell script, stays ignored.

.. _rest_api_listen_report:

Reporting that the REST service listens
=======================================

With ``--listen_report_file <file>``, ``ecflow_http`` reports in
``<file>`` that it listens on its port. The option serves mainly the
tests of ecFlow, which use it to recognise the service they started; it
is not needed to run the service.

-  The report is written once the port is bound, as a single line with
   the process id and the port, separated by a space (for example
   ``4321 8080``).
-  The report is written to a temporary file in the same directory,
   then renamed, so that it never appears partially written; a file or
   symbolic link already at ``<file>`` is replaced.
-  A relative ``<file>`` is taken from the directory in which the
   service starts.
-  The report is removed when the service
   :ref:`stops <rest_api_shutdown>` through the shutdown route,
   ``SIGTERM`` or ``SIGINT``, unless it no longer names the service.
-  A service that is killed, or that ends abnormally, leaves its report
   behind; a reader of the report checks that the process it names is
   still running.
-  The service refuses an empty ``<file>``.
-  The accepted ports are the same as without the option: 80, 443 and
   1024 to 49151.
-  When the report cannot be written, the service stops with exit
   status 1.

Command Line Options and Environment Variables
==============================================

REST API options can be controlled either with command line options or
with environment variables. All environment variables with "RESTAPI" are
new.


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
   * - --cert_directory
     - ECF_RESTAPI_CERT_DIRECTORY
     - $HOME/.ecflowrc/ssl
     - Directory where SSL certificates (server.crt and server.key) are found
   * - --ecflow_host
     - ECF_HOST
     - localhost
     - ecFlow server hostname
   * - --ecflow_port
     - ECF_PORT
     - 3141
     - ecFlow server port
   * - --listen_report_file
     -
     - none
     - File reporting the process id and port while the service listens,
       mainly for testing (see :ref:`rest_api_listen_report`)
   * - --max_polling_interval
     - ECF_RESTAPI_MAX_UPDATE_INTERVAL
     - 300 seconds
     - Maximum interval between ecFlow server updates, set to 0 to disable drift
   * - --no_ssl
     - ECF_RESTAPI_NOSSL
     - false
     - Disable SSL
   * - --polling_interval
     - ECF_RESTAPI_POLLING_INTERVAL
     - 10 seconds
     - Interval between ecFlow server updates
   * - --port,-p
     - ECF_RESTAPI_PORT
     - 8080
     - REST API port: 80, 443 or a value from 1024 to 49151
   * - --tokens_file
     - ECF_RESTAPI_TOKENS_FILE
     - api-tokens.json
     - Location of file where valid tokens (API keys) are found
   * - --verbose,-v
     - ECF_RESTAPI_VERBOSE
     - false
     - Enable verbose mode
   * - --version
     -
     -
     - Print the version of ecflow_http, then exit
   * - --help,-h
     -
     -
     - Print the options of ecflow_http, then exit

REST API uses the existing ecFlow environment variables to determine
ecFlow server location:

-  ECF_HOST: ecFlow server address

-  ECF_PORT: ecFlow server port

Two new environment variables are introduced:

-  ECF_RESTAPI_TOKEN_FILE: Location of file where API token hashes are
   found

-  ECF_RESTAPI_CERT_DIRECTORY: Directory where server.crt and server.key
   files are located. If not specified, **$HOME/.ecflowrc/ssl** is used.

.. _rest_api_permissions:

Servers using Permissions
=========================

The REST API does not support :ref:`Permissions attributes <permissions_attribute>`. Against an ecFlow server that has
a server Permissions attribute, the REST API refuses every request, read or write, whatever its route, with the status
``403`` and a message stating that the REST API does not support Permissions:

.. code:: json

  {"code": 403, "message": "The REST API does not support Permissions: ...", "path": "/v1/suites", "method": "GET"}

The REST API learns that the server uses Permissions by reading the server attribute
(``ecflow_client --permissions read /``) at each refresh of its copy of the tree, and at each check for news:

- a success, or a denial naming a role, means that the server uses Permissions;
- any other answer means that it does not: a server without a server attribute replies that ``/`` has no Permissions
  attribute, and a server older than the Permissions attribute does not know the request.

The REST API also refuses requests when a refresh is denied by Permissions, or when the refreshed tree carries the
server Permissions attribute.

Notes:

- On a server without a server attribute, each of these reads is a failed request, which the server writes to its
  log, e.g. ``ERR:[10:50:22 18.11.2026] --permissions: / has no Permissions attribute``.
- On a server older than the Permissions attribute, each read is a request the server cannot decode, and rejects.

It refuses requests from its start, and until a refresh succeeds with a tree that carries no server attribute. Against
a server without a server attribute, it works as described below.

Authentication
==============

For HTTP methods POST, PUT and DELETE, authentication is always required
for user commands. Use HTTPS when sending credentials. The connection
between the REST service and the backend ecFlow server is configured
separately.

The standalone REST service does not require credentials for GET
requests, regardless of whether the backend runs on the same host. The
service listens on all IPv4 interfaces. Restrict access to the listener
to trusted clients if anonymous reads or :ref:`shutdown <rest_api_shutdown>`
are not appropriate for the deployment.

Similarly, child commands can be run without authentication and SSL, as
they are not authentication (in the traditional sense).

+-----------------+------------------+---------------------------------+
| Command type    | HTTP method      | Authentication required         |
+=================+==================+=================================+
| user            | POST,PUT,DELETE  | yes                             |
+-----------------+------------------+---------------------------------+
| user            | GET              | no                              |
+-----------------+------------------+---------------------------------+
| child           | PUT,GET          | no                              |
+-----------------+------------------+---------------------------------+

Basic Authentication
--------------------

Basic authentication is done with username and password. ecFlow server
acts as the authenticator, REST API is only passing the credentials
forward.

For instructions how the set the ecFlow server authentication, see
:ref:`Black list file <black_list_file>`.

The username and password are passed to REST API using standard HTTP
basic authentication mechanism. For example, with curl option ``--user``.

Token Based Authentication
--------------------------

REST api supports simple token-basic authentication. In this setting the
api will verify a token's validity and grant access to ecFlow server if
token is valid. ecFlow server itself does not know about the token. REST
api acts as a proxy for the user.

The token should be passed to the api with http header in a standard
fashion:

.. code-block:: text

  Authorization: Bearer <TOKEN>

Or with a custom header:

.. code-block:: text

  X-API-Key: <TOKEN>

The token itself is just an random alphanumerical string that does not
contain any information in itself. REST API does not support JWT's.

To authenticate the token, the API needs to have a local database of
valid tokens. Currently the only supported database backend is file in
json format. The API will search the token from current working directory
with name "api-tokens.json". Location can be changed with environment
variable :code:`ECF_API_TOKEN_FILE`. The API will automatically check the file
for changes every 20 seconds.

The contents of the json file are:

.. code-block:: json

  [
    {
      "hash": "...",
      "description": "...",
      "expires_at": "yyyy-mm-ddTHH:MM:SSZ",
      "revoked_at": "yyyy-mm-ddTHH:MM:SSZ"
    }
  ]

And the field values are:

-  **hash** : hashed and salted token, format is identical to python
   library 'werkzeug': METHOD$SALT$HASH

-  **description**: a free-form description of token (application)

-  **expires_at**: iso8601 timestamp when this token will expire in UTC
   time, OPTIONAL: if missing or zero length, no expiration time is set

-  **revoked_at**: iso8601 timestamp when this token was revoked in UTC
   time, OPTIONAL: if missing or zero length, no revoke time is set

Currently supported hashing algorithms are:

-  sha256 (hmac)

-  pbkdf2 sha256

A token file can be created with a simple script:

.. code-block:: bash

  > cat create-token-file.sh
  set -eu

  desc=$1
  pw=$2
  salt=$(openssl rand -hex 8)
  method=sha256
  hash=$(echo -n $pw | openssl sha256 -hmac "$salt")
  expires=$(gdate +"%Y-%m-%dT%H:%M:%SZ" -d 'tomorrow') # token expires in 24 hrs

  jq --null-input \
    --arg hash "$method\$$salt\$$hash" \
    --arg desc "$desc" \
    --arg exp "$expires" \
    '[{ "hash" : $hash, "description" : $desc, "expires_at" : $exp }]'


Run the script for application "my app" using token
"myrandomtokenstring":

.. code-block:: bash

  > sh create-token-file.sh "my app" myrandomtokenstring
  [
    {
      "hash": "sha256$75f838a880872d20$ca8391ae4e3dc53d68befac3ab0f6f6c13ad2a770fc1e06fb7a7fba87169f21d",
      "description": "my app",
      "expires_at": "2022-10-07T11:23:02Z"
    }
  ]

API v1 Documentation
====================

The API supports operations using GET, POST, PUT and DELETE methods.
Generally the last word of the URL defines the target of the query. For
example, https://localhost/v1/suites. There are ten different
supported targets:

-  attributes
-  definition
-  info
-  output
-  persona
-  ping
-  script
-  status
-  suites
-  tree

A short description of the targets.

API Targets
-----------

attributes
~~~~~~~~~~

Attributes are properties of a node. Supported REST methods are: GET,
POST, PUT, DELETE.

definition
~~~~~~~~~~

Definition is the definition of an ecflow suite or a part of it in the
ecflow domain specific language. Supported REST methods are: GET, PUT.

info
~~~~

Info provides a compact summary of one or more nodes: absolute path, current runtime state,
and the timestamp of the last state change. Supports query parameters to traverse the node
subtree recursively, restrict results to specific node kinds (suite, family, task, alias), and
filter by state. Supported REST methods are: GET.

output
~~~~~~

Output target is used to retrieve the task output. Supported REST
methods are: GET

persona
~~~~~~~

The Persona of a node names the account under which a server enabling Personas runs the job, kill and status commands
of the node. Supported REST methods are: GET, POST, PUT, DELETE.

ping
~~~~

Pings the ecflow server from the REST api. Supported REST methods are:
GET.

script
~~~~~~

Scripts are the files that ecflow executes when running tasks. It is
possible to view a script content. Supported REST methods are: GET.

suites
~~~~~~

This target is used to either list all current suites or to create a new
suite. Supported REST methods are: GET, POST.

status
~~~~~~

This target is used to access the runtime status of a node. Supported
REST methods are: GET, PUT.

tree
~~~~

This is a special target that shows a tree-view of the ecflow node
structure. Supported REST methods are: GET.

API v1 supports the following endpoints -- specification for each endpoing can be found in the related subsections.

.. list-table:: List of Endpoints
   :header-rows: 1

   * - Endpoint
     - Method(s)
     - Description
   * - /v1/suites
     - POST, GET
     - Operations related to Suites
   * - /v1/suites/tree
     - GET
     - Operations related to Suite trees
   * - /v1/suites/info
     - GET
     - Obtain compact info aggregated across all suites
   * - /v1/suites/{path}
     - DELETE
     - Operations related to Nodes
   * - /v1/suites/{path}/tree
     - GET
     - Operations related to Node trees
   * - /v1/suites/{path}/definition
     - GET, PUT, DELETE
     - Operations related to Node definitions
   * - /v1/suites/{path}/status
     - GET, PUT
     - Operations related to Node status
   * - /v1/suites/{path}/info
     - GET
     - Obtain compact Node info (path, state, state change time)
   * - /v1/suites/{path}/attributes
     - POST, GET, PUT, DELETE
     - Operations related to Node attributes
   * - /v1/suites/{path}/persona
     - POST, GET, PUT, DELETE
     - Operations related to the Persona of a Node
   * - /v1/suites/{path}/script
     - GET
     - Obtain Node script
   * - /v1/suites/{path}/output
     - GET
     - Obtain Node job output
   * - /v1/server/status
     - GET, PUT
     - Operations related to server status
   * - /v1/server/attributes
     - POST, GET, PUT, DELETE
     - Operations related to server attributes
   * - /v1/server/ping
     - GET
     - Ping server
   * - /v1/statistics
     - GET
     - Obtain REST API statistics

.. note::

  All API v1 endpoints allow the Query Parameters.

  .. list-table::
     :header-rows: 1

     * - Name
       - Value
       - Comment
     * - filter
       - a.b.c[0]
       - filter returned json
     * - key
       - abcdf
       - API key (token), if client is unable to pass the key with HTTP headers

Endpoint :code:`/v1/suites`
---------------------------

**Create** a new Suite
~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites`
   * - Method
     - :code:`POST`
   * - Description
     - **Create** a new suite
   * - Parameters
     - *none*
   * - Payload
     - See below for details of the payload used to create a new suite.
   * - Response
     - :code:`{"ok"}`
   * - Example
     - :code:`curl -X POST https://localhost:8080/v1/suites -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"definition": "suite test2\n family a\n task a\n endfamily\nendsuite"}'`

Payload to create a new Suite
"""""""""""""""""""""""""""""

.. code-block:: json

  {
    "definition": "...",
    "auto_add_externs": "true|false"
  }

where

- :code:`definition` is the definition of one or more suites, with the same rules as a definition file
- :code:`auto_add_externs` (optional) indicates whether to automatically add external triggers; default: :code:`false`

The request is refused with the status code 400, and nothing is changed on the server, when the definition has either:

- a line that is not a valid statement
- no suite, for example only comments

List all Suites
~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the list with all suites
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`["a", "b", "c"]`

Endpoint :code:`/v1/suites/tree`
--------------------------------

Obtain the tree of all Suites
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/tree`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** a tree with all suites
   * - Parameters
     - :code:`content`, (optional), possible values: :code:`basic`, :code:`full`

       :code:`with_id`, (optional), possible values: :code:`true`, :code:`false`

       :code:`gen_vars`, (optional), possible values: :code:`true`

   * - Payload
     - *empty*
   * - Response
     - See :ref:`below <response with suite tree>` for details.

.. _response with suite tree:

Response with Suite tree
""""""""""""""""""""""""

When query parameter :code:`content` is not provided, or query parameter is :code:`content=basic`, the basic Suite tree is provided:

.. code:: json

    {
      "suite": {
        "family": {
          "task": ""
          }
      }
    }

When query parameter :code:`content=full` is used, the full Suite tree is provided:

.. code:: json

  {
    "some_suite": {
      "type": "suite",
      "state": {
        "node": "active",
        "default": "complete"
      },
      "attributes": [
        {
          "name": "YMD",
          "value": "20100114",
          "const": false,
          "type": "variable"
        }
      ],
      "children": {
        "some_family": {
          "type": "family",
          "state": {
            "node": "active",
            "default": "unknown"
          },
          "attributes": [],
          "children": {
            "some_task": {
              "type": "task",
              "state": {
                "node": "active",
                "default": "unknown"
              },
              "attributes": [
                {
                  "name": "some_label",
                  "value": "value",
                  "type": "label"
                },
                {
                  "name": "some_meter",
                  "min": 0,
                  "max": 30,
                  "value": 0,
                  "type": "meter"
                },
                {
                  "name": "some_event",
                  "value": false,
                  "initial_value": false,
                  "type": "event"
                }
              ],
              "aliases": {}
            }
          }
        }
      }
    }
  }

When query parameters :code:`content=full&with_id=true` are used, the full Suite tree with ids is provided:

.. code:: json

  {
    "some_suite": {
      "type": "suite",
      "id": "/some_suite",
      "state": {
        "node": "active",
        "default": "complete"
      },
      "attributes": [
        {
          "name": "YMD",
          "value": "20100114",
          "const": false,
          "type": "variable"
        }
      ],
      "children": {
        "some_family": {
          "type": "family",
          "id": "/some_suite/some_family",
          "state": {
            "node": "active",
            "default": "unknown"
          },
          "attributes": [],
          "children": {
            "some_task": {
              "type": "task",
              "id": "/some_suite/some_family/some_task",
              "state": {
                "node": "active",
                "default": "unknown"
              },
              "attributes": [
                {
                  "name": "some_label",
                  "value": "value",
                  "type": "label"
                },
                {
                  "name": "some_meter",
                  "min": 0,
                  "max": 30,
                  "value": 0,
                  "type": "meter"
                },
                {
                  "name": "some_event",
                  "value": false,
                  "initial_value": false,
                  "type": "event"
                }
              ],
              "aliases": {}
            }
          }
        }
      }
    }
  }

When using the query parameter :code:`gen_vars=true` the generated variables are included in the :code:`attributes` section.
Generated variables can be identified by a :code:`generate` attribute set to :code:`true`.

Endpoint :code:`/v1/suites/info`
--------------------------------

Obtain Node information (across Suites)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/info`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** compact Node information aggregated across *all* suites. Without :code:`recursive=1`, only the
       root node of each suite is included. With :code:`recursive=1`, all nodes in all suites
       are collected. See more details of query parameters provided with :code:`/v1/suites/{path}/info`.
   * - Parameters
     - :code:`recursive`, (optional), possible values: :code:`1` (only the value :code:`1` activates recursive traversal; any other value is treated as non-recursive)

       :code:`type`, (optional), possible values: comma-separated list of node kinds

       :code:`state`, (optional), possible values: comma-separated list of state names

       :code:`sortby`, (optional), possible values: :code:`[+|-]{path|state|state_change_time}`

       :code:`count`, (optional), possible values: non-negative integer

   * - Payload
     - *empty*
   * - Response
     - See :ref:`below <response with node info>` for response format details.
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/info`

       :code:`curl https://localhost:8080/v1/suites/info?recursive=1`

       :code:`curl "https://localhost:8080/v1/suites/info?recursive=1&type=task&state=aborted"`

       :code:`curl "https://localhost:8080/v1/suites/info?recursive=1&type=task&state=aborted&sortby=-state_change_time&count=10"`

Endpoint :code:`/v1/suites/{path}`
----------------------------------

Delete a Node
~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}`
   * - Method
     - :code:`DELETE`
   * - Description
     - **Delete** the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"ok"}`

Endpoint :code:`/v1/suites/{path}/tree`
---------------------------------------

Obtain the tree of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/tree`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** a tree view of the node at :code:`/{path}`
   * - Parameters
     - :code:`content`, (optional), possible values: :code:`basic`, :code:`full`

       :code:`with_id`, (optional), possible values: :code:`true`, :code:`false`

       :code:`gen_vars`, (optional), possible values: :code:`true`

   * - Payload
     - *empty*
   * - Response
     - Same as :ref:`Suite tree <response with suite tree>`.

Endpoint :code:`/v1/suites/{path}/definition`
---------------------------------------------

Obtain the definition of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/definition`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the definition of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"definition": "<defs>"}`, where :code:`<defs>` is the content of associated .def file

Update the definition of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/definition`
   * - Method
     - :code:`PUT`
   * - Description
     - **Add** or **replace** a family or a task directly inside the node at :code:`/{path}`, which is the parent
   * - Parameters
     - *none*
   * - Payload
     - See below for details of the payload used to update the definition of an existing node.
   * - Response
     - :code:`{"message": "Node updated successfully"}`

Payload to update the definition of a Node
""""""""""""""""""""""""""""""""""""""""""

.. code-block:: json

  {
    "definition": "...",
    "force": false
  }

where

- :code:`definition` is the definition of exactly one family or task, with everything inside it and without the suite
  around it, with the same rules as a definition file
- :code:`force` (optional) indicates whether to go on even when a task or alias anywhere inside the parent is
  active or submitted, which might create :term:`zombies <zombie>`; this is the :code:`force` option of
  :code:`ecflow_client --replace`. Default: :code:`false`

The path is the one of the parent, and the name of the node is taken from the definition:

- when the parent has no node with this name, the node is added
- when the parent has a node with this name, that node is replaced as a whole, with everything inside it

For example, with this definition:

.. code-block:: text

  family f
    task t
  endfamily

- :code:`PUT /v1/suites/s/definition` adds the family :code:`/s/f`, or replaces it
- :code:`PUT /v1/suites/s/f/definition` does **not** replace :code:`/s/f`; it adds, or replaces, the family
  :code:`/s/f/f` inside it

.. note::

  This differs from :code:`ecflow_client --replace`, where the path is the one of the node to replace, and the
  definition holds the whole suite.

.. warning::

  The parent is sent to the server as a whole, without any state. The parent, and every node inside it, loses its
  current state, such as its status and the current value of its labels, except for being suspended.

The request is refused with the status code 400, and nothing is changed on the server, when the definition has either:

- a line that is not a valid statement
- no node, for example only comments
- a suite
- more than one node at the top level, for example two tasks without a family around them; each of these nodes needs
  its own request

It is also refused with the status code 400 when the parent is a task or an alias.

Delete a Node
~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/definition`
   * - Method
     - :code:`DELETE`
   * - Description
     - **Delete** the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"message": "Node deleted successfully"}`

Endpoint :code:`/v1/suites/{path}/status`
-----------------------------------------

Obtain a Node status
~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/status`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the status of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"status":"aborted"}`
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/path/to/node/status`

       :code:`curl https://.../v1/suites/path/to/node/status?filter=default_status`

Update a Node status
~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/status`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** the status of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"status":"..."}`

Payload to update Node status (by User)
"""""""""""""""""""""""""""""""""""""""

When updating node status with a user command, with user authentication, the request payload is as follows:

.. code-block:: json

  {
    "action": "abort|archive|begin|complete|defstatus|execute|requeue|rerun|restore|resume|submit|suspend",
    "recursive": false,
    "force": false
  }

where

-  :code:`action`: Name of the action that is taken against the given path
-  :code:`recursive` (optional): Specify if same action is run recursive through the
   children of the node. Note: not all actions support recursive
   operation. Default: false
-  :code:`force` (optional): Only used by :code:`action=archive`, to archive the node even when it has
   active tasks; this is the :code:`force` option of :code:`ecflow_client --archive`. Default: false

When :code:`action=defstatus`, the following additional options are necessary:

.. code-block:: text

  {
    ...
    "name": "defstatus",
    "defstatus_value": "aborted|complete|queued|suspended|unknown"
  }

Payload to update Node status (by Task)
"""""""""""""""""""""""""""""""""""""""

When updating the node status from a task (i.e. from a script with child command authentication), the request payload is as follows:

.. code-block:: json

  {
    "ECF_NAME": "...",
    "ECF_PASS": "...",
    "ECF_RID": "...",
    "ECF_TRYNO": "...",
    "ECF_TIMEOUT": 3600,
    "ECF_ZOMBIE_TIMEOUT": 1800,
    "action": "abort|complete|init|wait"
  }

where

-  :code:`action` is the name of the action to be taken taken
-  :code:`ECF_NAME`, :code:`ECF_PASS`, :code:`ECF_RID`, and :code:`ECF_TRYNO` are ecFlow generated parameters
-  :code:`ECF_TIMEOUT` and :code:`ECF_ZOMBIE_TIMEOUT` are optional integers, in seconds, with the same meaning,
   defaults and accepted range as the :term:`ECF_TIMEOUT` and :term:`ECF_ZOMBIE_TIMEOUT` environment variables
   of :term:`ecflow_client`; a value outside the accepted range is adjusted to the nearest limit

When :code:`action=abort`, the followign additional parameters are necessary:

.. code-block:: text

  {
    ...
    "name": "abort",
    "abort_why": "..."
  }

When :code:`action=wait`, the followign additional parameters are necessary:

.. code-block:: text

  {
    ...
    "name": "wait",
    "wait_expression": "..."
  }

Endpoint :code:`/v1/suites/{path}/attributes`
---------------------------------------------

Create a new Node attribute
~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/attributes`
   * - Method
     - :code:`POST`
   * - Description
     - **Create** new attribute for the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"...","name":"...","value":"..."}`
   * - Response
     - :code:`{"message": "Attribute added successfully"}`

Obtain all Node attributes
~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/attributes`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the attributes of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - See :ref:`below <response with node attributes>` for details
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/path/to/node/attributes`

.. _response with node attributes:

Response with Node attributes
"""""""""""""""""""""""""""""

The response to a request for node attributes has the following JSON format.
Notice how the node variables are separated from inherited variables.
The inherited variables grouped by ancestor node, each identified by the node name and absolute path.

.. code-block:: text

  {
    "path": "..."

    "meters": [ { ... }, ... ],
    "limits": [ { ... }, ... ],
    "inlimits": [ { ... }, ... ],
    "events": [ { ... }, ... ],
    "labels": [ { ... }, ... ],
    "dates": [ { ... }, ... ],
    "days": [ { ... }, ... ],
    "crons": [ { ... }, ... ],
    "times": [ { ... }, ... ],
    "todays": [ { ... }, ... ],
    "repeat": { ... },
    "trigger": { ... },
    "complete": { ... },
    "flag": { ... },
    "late": { ... },
    "zombies": [ { ... }, ... ],
    "generics": [ { ... }, ... ],
    "queues": [ { ... }, ... ],
    "autocancel": { ... },
    "autoarchive": { ... },
    "autorestore": { ... },
    "avisos": [ { ... }, ... ],
    "mirrors" : [ { ... }, ... ],
    "persona": "..." | null,
    "effective_persona": "..." | null,
    "effective_persona_origin": "..." | null,
    "variables": [
      {
        "name": "..."
        "value": "...",
        "const": true|false
      },
      {
        "name": "..."
        "value": "...",
        "generated": true        # only present if the variable is generated
        "const": true|false
      },
      ...
    ]
    "inherited_variables": [
      {
        "name": "...<node-name>..."
        "path": "...<node-path>...",
        "variables: [
          {
            "name": "..."
            "value": "...",
            "type": "variable",
            "const": true|false
          },
          {
            "name": "..."
            "value": "...",
            "type": "variable",
            "generated": true    # only present if the variable is generated
            "const": true|false
          },
          ...
        ]
      },
      ...
    }
  }

The response never holds a :term:`permissions` attribute: the REST API refuses every request against a server that
uses them (see :ref:`rest_api_permissions`).

Update a Node attribute
~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/attributes`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** the attribute of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"...","name":"...","value":"..."}`
   * - Response
     - :code:`{"message":"Attribute changed successfully"}`

Payload to update Node Attribute (by User)
""""""""""""""""""""""""""""""""""""""""""

When updating a node attribute using a user command, with user authentication, the request payload is as follows:

.. code-block:: json

  {
    "name": "...",
    "type": "event|generic|inlimit|label|late|limit|meter|queue|time|today|trigger|variable",
    "value": "...",
    "old_value": "...",
    "min": "...",
    "max": "..."
  }

where

- :code:`name` is the name of the attribute
- :code:`type` is the type of the attribute
- :code:`value` is the value of the attribute, after the operation is complete. This is not necessary when :code:`type` is :code:`delete`.
- :code:`old_value` is used when updating attributes that do not have a name. In this case, :code:`old_value` specifies which attribute(s) are changed.

When :code:`type` is :code:`event`, the :code:`value` must be:

- :code:`true` or :code:`set`, if the event is to be set
- :code:`false` or :code:`clear`, if the event is to be cleared

When :code:`type` is :code:`limit`, the following keys must be

- :code:`value`, if the value of the limit is to be updated
- :code:`max`, if the upper limit of the limit is to be updated

When :code:`type` is :code:`meter`, the following keys are necessary:

- :code:`value`
- :code:`min`
- :code:`max`

When :code:`type` is :code:`today` or :code:`time`, the following keys are necessary:

- :code:`value` when setting the new value
- :code:`old_value` to specify the (possible multiple) attributes to be updated
- :code:`name` is not required

For unnamed attributes, such as :code:`repeat` or :code:`late`, consider that

- :code:`name` is not required

When :code:`type` is :code:`repeat`, the :code:`value` is the value given to
:code:`ecflow_client --alter change repeat`: either a plain value, which becomes
the current value, or a list of options applied together, such as
:code:`"--begin 20260101 --end 20261231 --current 20260115"`
(see :ref:`Changing a Repeat <alter_cli_change_repeat>`).

Payload to update Node attribute (by Task)
""""""""""""""""""""""""""""""""""""""""""

When updating a node attribute from a task (i.e. from a script with child command authentication), the request payload is as follows:

.. code-block:: json

  {
    "ECF_NAME": "...",
    "ECF_PASS": "...",
    "ECF_RID": "...",
    "ECF_TRYNO": "...",
    "ECF_TIMEOUT": 3600,
    "ECF_ZOMBIE_TIMEOUT": 1800,
    "name": "...",
    "type": "event|label|limit|meter|queue",
    "value": "...",
    "queue_action": "...",
    "queue_step": "...",
    "queue_path": "..."
  }

where

- :code:`name` is the name of the attribute
- :code:`ECF_NAME`, :code:`ECF_PASS`, :code:`ECF_RID`, and :code:`ECF_TRYNO` are ecFlow generated parameters
- :code:`ECF_TIMEOUT` and :code:`ECF_ZOMBIE_TIMEOUT` are optional integers, in seconds, with the same meaning,
  defaults and accepted range as the :term:`ECF_TIMEOUT` and :term:`ECF_ZOMBIE_TIMEOUT` environment variables
  of :term:`ecflow_client`; a value outside the accepted range is adjusted to the nearest limit

When updating :code:`queue` attributes, the parameter :code:`value` is **not** used, and the following additional parameters are required:

.. code-block:: text

  {
    ...
    "queue_action": "...",
    "queue_step": "...",
    "queue_path": "..."
  }

The :code:`queue_step` and :code:`queue_path` parameters are optional.  The parameter :code:`queue_step` should only be
provided when the :code:`queue_action` is either :code:`complete` or :code:`aborted`.  If the field :code:`queue_path`
is provided the server will search for the queue only on the named node, otherwise, the absense of the
:code:`queue_path` parameter triggers the upward search of the queue starting from the target node (i.e. the node named
by ECF_NAME) through the node tree.

Response to update Node attribute (by Task)
"""""""""""""""""""""""""""""""""""""""""""

The typical response to updating a node attribute has the following format

.. code-block:: json

  {
    "message": "..."
  }

However, when updating an attribude of type :code:`queue` the response body has additional information.
When the requesting :code:`queue_action` is :code:`active`, the response will contain

.. code-block:: json

  {
    "message": "...",
    "step": "<selected-step>"
  }

and when the requesting :code:`queue_action` is :code:`no_of_aborted`, the response will contain

.. code-block:: json

  {
    "message": "...",
    "no_of_aborted": "<current-number-of-queued-or-aborted-steps>"
  }

Delete a Node attribute
~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/attributes`
   * - Method
     - :code:`DELETE`
   * - Description
     - **Delete** the attribute of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"...","name":"..."}`
   * - Response
     - :code:`{"message":""Attribute deleted successfully"}`

Endpoint :code:`/v1/suites/{path}/persona`
------------------------------------------

The Persona of a node names the account of the operating system under which a server enabling Personas runs the job,
kill and status commands of the node (:code:`ECF_JOB_CMD`, :code:`ECF_KILL_CMD` and :code:`ECF_STATUS_CMD`). It is
not an attribute of :code:`/v1/suites/{path}/attributes`, which refuses the type :code:`persona` (status 400).

The Persona of a node is described by:

- :code:`persona`: the Persona held by the node itself, or :code:`null`;
- :code:`effective_persona`: its effective Persona (its own, otherwise that of its closest ancestor holding one, up to
  the suite), or :code:`null`, its commands then running as the server account;
- :code:`effective_persona_origin`: the path of the node holding the effective Persona, or :code:`null`.

The same keys appear in the attributes of a node, and in each node of a tree with :code:`content=full`.

A change is sent to the server as the authenticated user: the user named with Basic authentication, or the account
of the REST service with a token, as for any request with a token. Every holder of a token can therefore set any
Persona that the account of the REST service can set. A change is answered with the Persona of the node as the server
reads it in a second request, after the change: a change made meanwhile by another client shows, and when that read
fails, the answer has status 502 and says that the change was applied (a failure of the change itself is told by its
reason). A read of the Persona is not forwarded to the server: like the attributes and the tree, it answers from the
definitions held by the REST service, which follow the server shortly after.

A request is refused with status 400 for an invalid Persona or an alias (which holds no Persona; its attributes and
tree show the Persona of its task), 404 for an unknown node or, on update and remove, a node without a Persona, and 409
when creating the Persona of a node that already has one; the reason is in the message.

Create the Persona of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/persona`
   * - Method
     - :code:`POST`
   * - Description
     - **Create** the Persona of the node at :code:`/{path}`, which has none
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"persona":"user"}`
   * - Response
     - The Persona of the node, as above (status 201)

Obtain the Persona of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/persona`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the Persona of the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"path":"...","persona":...,"effective_persona":...,"effective_persona_origin":...}`
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/path/to/node/persona`

Update the Persona of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/persona`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** the Persona of the node at :code:`/{path}`, which has one
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"persona":"user"}`
   * - Response
     - The Persona of the node, as above

Remove the Persona of a Node
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/persona`
   * - Method
     - :code:`DELETE`
   * - Description
     - **Remove** the Persona of the node at :code:`/{path}`, which has one
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - The Persona of the node, as above

Endpoint :code:`/v1/suites/{path}/script`
-----------------------------------------

Obtain the Node script
~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/script`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the script associated to the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"script": "..."}`
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/path/to/node/script`

Update the Node script
~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/script`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** the script associated to the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"script": "..."}`
   * - Response
     - :code:`{"message": "Script updated successfully"}`

Payload to update Node script
"""""""""""""""""""""""""""""

.. warning::

   A script can only be updated through the REST API if it already exists in the server.

.. code-block:: json

  {
    "script" : "..."
  }

Endpoint :code:`/v1/suites/{path}/output`
-----------------------------------------

Obtain the Node job output
~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/output`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the job output associated to the node at :code:`/{path}`
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"job_output": "..."}`
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/path/to/node/output`

Endpoint :code:`/v1/suites/{path}/info`
----------------------------------------

Obtain Node information
~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/suites/{path}/info`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** compact info for the node at :code:`/{path}`: absolute path, current runtime state, and the
       ISO 8601 timestamp of the last state change. Returns a JSON array; each element describes one node.
       The array always contains at least the requested node, unless a filter excludes it.
   * - Parameters
     - :code:`recursive`, (optional), possible values: :code:`1` (only the value :code:`1` activates recursive traversal; any other value is treated as non-recursive)

       :code:`type`, (optional), possible values: comma-separated list of node kinds

       :code:`state`, (optional), possible values: comma-separated list of state names

       :code:`sortby`, (optional), possible values: :code:`[+|-]{path|state|state_change_time}`

       :code:`count`, (optional), possible values: non-negative integer

   * - Payload
     - *empty*
   * - Response
     - See :ref:`below <response with node info>` for details.
   * - Example
     - :code:`curl https://localhost:8080/v1/suites/my_suite/info`

       :code:`curl https://localhost:8080/v1/suites/my_suite/info?recursive=1`

       :code:`curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&type=task,alias"`

       :code:`curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&state=active,queued"`

       :code:`curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&sortby=-state_change_time"`

       :code:`curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&state=aborted&sortby=path&count=10"`

.. _response with node info:

Response with Node info
"""""""""""""""""""""""

The response is a JSON array. The following is an example of the fields for each element of the array:

.. code-block:: json

  [
    {
      "path": "/suite1/family/task1",
      "state": "active",
      "state_change_time": "2024-06-22T10:30:00"
    },
    {
      "path": "/suite1/family/task2",
      "state": "submitted",
      "state_change_time": "2024-06-22T09:21:10"
    },
    {
      "path": "/suite2/family",
      "state": "unknown",
      "state_change_time": null
    }
  ]

where

- :code:`path` is the absolute path of the node in the ecFlow node tree
- :code:`state` is the current runtime state of the node (see valid state values below)
- :code:`state_change_time` is the ISO 8601 timestamp (YYYY-MM-DDTHH:MM:SS) of the last state change, or :code:`null`
  if the suite containing the node has not been started yet (i.e. :code:`begin` has not been called)

Query Parameters
""""""""""""""""

.. list-table::
   :header-rows: 1

   * - Parameter
     - Value
     - Description
   * - :code:`recursive`
     - :code:`1`
     - Traverse the node subtree depth-first and include all descendant nodes in the response.
       Without this parameter, or when set to any value other than :code:`1`, only the node at
       :code:`/{path}` itself is included.
   * - :code:`type`
     - comma-separated list of node kinds
     - Restrict the result to nodes whose kind matches one of the listed values.
       Valid kinds are :code:`suite`, :code:`family`, :code:`task`, :code:`alias`.
       Multiple kinds are combined as a union. When :code:`recursive=1`, container nodes are still
       traversed even when they are excluded by the filter, so descendant tasks or aliases remain
       reachable. Any other value, including uppercase variants, results in an HTTP :code:`400 Bad Request` error.
   * - :code:`state`
     - comma-separated list of state names
     - Restrict the result to nodes whose current runtime state matches one of the listed states.
       Multiple states are combined as a union (a node is included if it matches *any* of them).
       Duplicate state names are accepted. Only the following lowercase values are valid:
       :code:`unknown`, :code:`complete`, :code:`queued`, :code:`aborted`, :code:`submitted`, :code:`active`.
       Any other value, including uppercase variants, results in an HTTP :code:`400 Bad Request` error.
   * - :code:`sortby`
     - :code:`[+|-]{path|state|state_change_time}`
     - Sort the response array. An optional leading :code:`+` (or no prefix) means ascending order;
       :code:`-` means descending order. The sort field must be one of :code:`path` (lexicographic),
       :code:`state` (lexicographic), or :code:`state_change_time` (ISO 8601 string comparison;
       :code:`null` values sort first in ascending order, last in descending order).
       Sorting is stable. Any other value results in an HTTP :code:`400 Bad Request` error.

       .. note::

          In URL query strings the :code:`+` character is reserved and is often decoded as a
          space by HTTP clients and servers.
          When specifying ascending order explicitly, consider using the percent-encoded form
          :code:`%2B` instead (e.g. :code:`sortby=%2Bpath`) to avoid ambiguity.

          The :code:`-` prefix for descending order requires no encoding.

   * - :code:`count`
     - non-negative integer
     - Limit the number of items in the response array. Applied after filtering and sorting.
       Omitting this parameter returns all matching entries. A negative value results in an
       HTTP :code:`400 Bad Request` error.

All parameters are fully composable: when used together a node is included in the response
only if it satisfies all active filters simultaneously, after which the result is sorted
and truncated to the requested count.

Usage examples
""""""""""""""

Return info for a single node:

.. code-block:: bash

  curl https://localhost:8080/v1/suites/my_suite/info

Return info for all nodes in the subtree rooted at :code:`/my_suite/my_family`:

.. code-block:: bash

  curl https://localhost:8080/v1/suites/my_suite/my_family/info?recursive=1

Return only tasks and aliases across an entire suite:

.. code-block:: bash

  curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&type=task,alias"

Return only active or queued tasks across an entire suite:

.. code-block:: bash

  curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&type=task,alias&state=active,queued"

Return only aborted tasks across an entire suite (useful for monitoring):

.. code-block:: bash

  curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&type=task,alias&state=aborted"

Return all nodes sorted by most recently changed first:

.. code-block:: bash

  curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&sortby=-state_change_time"

Return the 10 most recently changed aborted tasks:

.. code-block:: bash

  curl "https://localhost:8080/v1/suites/my_suite/info?recursive=1&type=task&state=aborted&sortby=-state_change_time&count=10"

Endpoint :code:`/v1/server/status`
----------------------------------

Obtain the Server status
~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/status`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the server status information
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"statistics":{...}}`
   * - Example
     - :code:`curl https://localhost:8080/v1/server/status`

Update the Server status
~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/status`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** the server status (i.e. reload configuration)
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"action":"..."}`
   * - Response
     - :code:`{"message":"Server updated successfully"}`

Payload to update the Server Status
"""""""""""""""""""""""""""""""""""

.. code-block:: json

  {
    "action" : "reload_whitelist_file|reload_passwd_file|reload_custom_passwd_file"
  }

Endpoint :code:`/v1/server/attributes`
--------------------------------------

Create a new Server attribute
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/attributes`
   * - Method
     - :code:`POST`
   * - Description
     - **Create** a new server attribute
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"variable","name":"...","value":".."}`
   * - Response
     - :code:`{"message":"Attribute added successfully"}`

Obtain all Server attributes
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/attributes`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the server attributes
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"variables":[...]}`
   * - Example
     - :code:`curl https://localhost:8080/v1/server/attributes`

Update a Server attribute
~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/attributes`
   * - Method
     - :code:`PUT`
   * - Description
     - **Update** a server attribute
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"variable","name":"...","value":"..."}`
   * - Response
     - :code:`{"message":"Attribute changed successfully"}`

Delete a Server attribute
~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/attributes`
   * - Method
     - :code:`DELETE`
   * - Description
     - **Delete** a server attribute
   * - Parameters
     - *none*
   * - Payload
     - :code:`{"type":"variable","name":"..."}`
   * - Response
     - :code:`{"message":"Attribute deleted successfully"}`

Endpoint :code:`/v1/server/ping`
--------------------------------

Ping Server
~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/server/ping`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the rount-trip-time between ecflow_http and ecflow_server
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"host":"...","round-trip-time":"..."}`
   * - Example
     - :code:`curl https://localhost:8080/v1/server/ping`

Endpoint :code:`/v1/statistics`
-------------------------------

Obtain Server statistics
~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :stub-columns: 1
   :width: 100%
   :widths: 20 80

   * - Endpoint
     - :code:`/v1/statistics`
   * - Method
     - :code:`GET`
   * - Description
     - **Read** the ecflow_http statistics
   * - Parameters
     - *none*
   * - Payload
     - *empty*
   * - Response
     - :code:`{"num_requests":"...","num_errors":"..."}`
   * - Example
     - :code:`curl https://localhost:8080/v1/statistics`

OpenAPI Specification
---------------------

The OpenAPI specification file is available at `openapi.yaml <https://github.com/ecmwf/ecflow/blob/develop/Http/doc/openapi.yaml>`_.

.. note::

  The OpenAPI specification allows the graphical visualisation of the supported endpoints, using Swagger UI.

  To run Swagger UI in a container, use the following Docker file:

  .. code-block::

    FROM swaggerapi/swagger-ui
    ADD openapi.yaml /tmp
    ENV SWAGGER_JSON=/tmp/openapi.yaml

More Examples
-------------

Authentication options
~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

  curl [...] https://localhost:8080/v1/suites -H 'authorization: Bearer <MYTOKEN>'
  curl [...] https://localhost:8080/v1/suites -H 'x-api-key: <MYTOKEN>'
  curl [...] https://localhost:8080/v1/suites?key=<MYTOKEN>

Create a new family
~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

  curl -X PUT https://localhost:8080/v1/suites/test/definition -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"definition": "family b\nendfamily\n"}'

Create a new attribute
~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autoarchive","value":"+01:00"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autocancel","value":"+01:00"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autorestore","value":"/test/a"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"complete","value":"/test/a eq complete"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"cron","value":"-w 0,1 10:00"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"date","value":"1.*.*"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"day","value":"monday"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"event","name":"foo","value":"set"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"label","name":"foo","value":"bar"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"late","value":"-s +00:01 -a 14:30 -c +00:01"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"limit","name":"foo","value":"0"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"meter","name":"foo","value":"10","min":"0","max":"20"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"time","value":"+00:20"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"today","value":"03:00"}'
  curl -X POST https://localhost:8080/v1/suites/test/dynamic/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"variable","name":"foo","value":"bar"}'


Update an attribute value
~~~~~~~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autoarchive","value":"0"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autocancel","value":"0"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autorestore","value":"/test"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"complete","value":"/test/a eq active"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"cron","old_value":"-w 0,1 10:00","value":"23:00"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"date","old_value":"1.*.*","value":"2.*.*"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"day","old_value":"monday","value":"tuesday"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"event","name":"foo","value":false}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"label","name":"foo","value":"baz"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"late","old_value":"-s +00:01 -a 14:30 -c +00:01","value":"-c +00:01"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"limit","name":"foo","value":"6"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"meter","name":"foo","value":"15"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"time","old_value":"+00:20","value":"+00:25"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"today","old_value":"03:00","value":"03:00 05:00 01:00"}'
  curl -X PUT https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"variable","name":"foo","value":"baz"}'


Update status
~~~~~~~~~~~~~

.. code-block:: bash

  curl -X PUT https://localhost:8080/v1/suites/test/status -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"action":"complete"}'
  curl -X PUT https://localhost:8080/v1/suites/test/status -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"action":"requeue"}'


Delete an attribute
~~~~~~~~~~~~~~~~~~~

.. code-block:: bash

  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autoarchive"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autocancel"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"autorestore"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"complete","value":"/test/a eq active"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"cron","value":"23:00"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"date","value":"2.*.*"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"day","value":"tuesday"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"event","name":"foo"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"label","name":"foo"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"late","value":"-c +00:01"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"limit","name":"foo"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"meter","name":"foo"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"time","value":"+00:25"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"today","value":"03:00 05:00 01:00"}'
  curl -X DELETE https://localhost:8080/v1/suites/test/attributes -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>' -d '{"type":"variable","name":"foo"}'

Delete a suite
~~~~~~~~~~~~~~

.. code-block:: bash

  curl -X DELETE https://localhost:8080/v1/suites/test/definition -H 'content-type: application/json' -H 'authorization: Bearer <MYTOKEN>'


Implementation Details
======================

:code:`ecflow_http` is basically a wrapper that transforms requests in web-syntax to
ecflow syntax, and similarly transforms the results from plain-text to
valid json.

:code:`ecflow_http` is internally using the normal ClientInvoker method to
communicate with the server. From the ecFlow servers' point of view the
API is just another client.

:code:`ecflow_http` can done some things that the command line tool ecflow_client
cannot, mostly to enable adding attributes to existing suites.
ecflow_client can do to this to some attributes, but the API has a
broader support. The API also caches the server state and updates it
only in certain configurable intervals.

:code:`ecflow_http` will keep a cached copy of definitions in its memory. The copy
is updated by default every 10 seconds (adjustable with a command line
option). This means that when issuing a GET query to API, it will touch
the cached copy of definitions and no connection to ecFlow server is
made. There are some exceptions to this: when querying output, script,
server ping, server status a connections to ecFlow server is opened.
Also all altering commands PUT, POST and DELETE result in a connection
to ecFlow server.

.. list-table::
   :header-rows: 1

   * - Method
     - Endpoint
     - Will result into a connection to ecFlow server
   * - GET
     - v1/suites/.../output
     - YES
   * - GET
     - v1/suites/.../script
     - YES
   * - GET
     - v1/server/ping
     - YES
   * - GET
     - v1/server/status
     - YES
   * - POST
     - Any
     - YES
   * - PUT
     - Any
     - YES
   * - DELETE
     - Any
     - YES
   * - GET
     - Anything else
     - NO

:code:`ecflow_http` uses two external libraries, both libraries are header only
and licensed with MIT license:

-  `cpp-httplib <https://github.com/yhirose/cpp-httplib>`__: provides
   http server implementation.

-  `nlohmann/json <https://github.com/nlohmann/json>`__: provides json
   encoding/decoding functions

:code:`ecflow_http` supports the usual REST API versioning, meaning that the current
version is "v1" and that version number is a part of the URL. :code:`ecflow_http`
can support multiple different version side-by-side. The v1 code is
basically split into two files: **ApiV1.hpp/cpp**, and
**ApiV1Impl.hpp/cpp**. The first one registers the endpoints used to the
HTTP server and deals with all the HTTP specific things. The latter
(ApiV1Impl) contains all business logic: contacting ecflow server and
formulating requests/responses.

Compiled successfully with following compilers (CMAKE_BUILD_TYPE=Debug):

-  gnu

   -  8.5
   -  9.2
   -  10.3
   -  11.2
   -  12.0

-  clang

   -  11.1
   -  13.0
   -  14.0
   -  15.0

Update Interval Drift
---------------------

By default :code:`ecflow_http` will increase the update interval length for
ecFlow server if the :code:`ecflow_http` server is inactive. This is called drift.

For every one minutes that goes by without requests from users, the
update interval (given with :code:`--polling_interval`, default value 10
seconds) is increased linearly by one second. The default maximum value
is 300 seconds. Whenever :code:`ecflow_http` receives a request from user, the
update interval value is reset to normal value.

The maximum polling interval can changed with command line option
:code:`--max_polling_interval`. If drift is enabled, the minimum value is hard
coded to 30 seconds.
