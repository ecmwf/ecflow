.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _persona:

persona
///////

The **persona** attribute names the OS account under which the server runs the job, kill and status commands of a
node (``ECF_JOB_CMD``, ``ECF_KILL_CMD`` and ``ECF_STATUS_CMD``), and the commands producing its script
(``ECF_FETCH`` and ``ECF_SCRIPT_CMD``), when the server enables Personas. On a server shared
by several teams, each team can then run its jobs under its own account, with its own credentials (for example its
SSH keys), rather than under the account of the server.

.. note::

   Commands run as a Persona on Linux only: on any other platform, a server enabling Personas refuses to start, and
   a Persona has no effect on the account that runs commands.

The value is the name of an account:

.. code-block:: shell

    persona alice      # run the commands of this node as alice

Only the syntax of the name is checked when a Persona is set: the account need not exist then. The server checks the
account when it runs a command, and refuses to run the command when the account does not exist or may not be used.

Where a Persona applies
=======================

A suite, a family or a task holds at most one **persona**; an alias holds none. The **effective Persona** of a node
is:

- its own **persona**;
- otherwise, the **persona** of its closest ancestor holding one, up to the suite;
- otherwise, none: the commands of the node run as the **default Persona** of the server, when it has one (see
  :ref:`server_configuration_file`), or as the account of the server. The default Persona is not a Persona of the
  node: a read still shows none.

An alias uses the Persona of its task.

When the server enables Personas, the generated variable ``ECF_PERSONA`` names the effective or default Persona
selected for a task or alias. When generated, it takes precedence over a user or script-edit variable of the same
name. During script generation, use it to construct paths for that account:

.. code-block:: shell

    persona_user="%ECF_PERSONA:%"
    if [ -n "$persona_user" ]; then
        export ECF_AUTHTOKENS="/tokens/$persona_user/ecflowapirc"
    fi

The empty fallback in ``%ECF_PERSONA:%`` allows preprocessing to continue when the variable is absent, for example
when neither Persona applies or when checking job generation locally on a client.

In the following suite, the tasks of **acquisition** run as **alice**, and the task **plots** runs as **bob**:

.. code-block:: shell

    suite operations
      persona alice
      family acquisition
        task fetch
        task decode
      endfamily
      family products
        task plots
          persona bob
      endfamily
    endsuite

When the server does not enable Personas, the **persona** attributes are kept on the nodes, read and written as any
other attribute, but the commands run as the account of the server.

Who can set a Persona
=====================

A Persona is a value of the node, like any other attribute: whoever may change a node, under the authorisation of the
server, may set, change or remove its Persona, and name any account. The server applies no further rule on who brings
in which Persona. A change applies to the commands run after it, including the kill and status commands of a job
submitted before the change.

Managing Personas
=================

Besides the definition file, the Persona of a node is managed with ``ecflow_client --persona`` (see
:ref:`persona_cli`):

.. code-block:: shell

    ecflow_client --persona=create /operations alice
    ecflow_client --persona=read /operations/acquisition/fetch
    ecflow_client --persona=update /operations bob
    ecflow_client --persona=remove /operations

A read prints the node's own Persona, its effective Persona and the node holding it; ``<n/a>`` marks a value that
does not exist:

.. code-block:: shell

    persona=<n/a>
    effective=alice
    origin=/operations

The same operations are available in Python (:py:class:`ecflow.Persona`, ``Node.add_persona``, ``Client.persona``),
in the Rust client, in the :ref:`REST API <rest_api>`, and in ecFlowUI, which shows the Persona of each node and its
effective Persona in the information panel.

Versions
========

Personas are supported by ecFlow 5.20.0 or later. Nothing changes for a server whose definitions hold no Persona.
Once Personas are used, the clients and the servers must be of version 5.20.0 or later. A client of an earlier version
(``ecflow_client``, ecFlowUI, the Python module) does not know the keyword ``persona``:

- it refuses a definition file that holds a Persona;
- it retrieves the definitions of a server holding Personas without them, silently: the definitions it shows, prints
  or writes back (for example with ``--replace``) hold no Persona, and writing them back removes the Personas of the
  nodes replaced;
- its incremental synchronisation with that server fails as soon as a change sent to it carries the Persona of a node
  (a Persona created, changed or removed, or the attributes of a node holding one sent again in full, as after one is
  added or removed; not a change of the value of a meter, an event or a label alone), as it does not know such a
  change.

Moreover:

- a server of an earlier version rejects ``--persona``; the client then reports that the server is older than
  5.20.0, when the server tells its version (over HTTP, the client asks it, and a server refusing the user that
  request leaves the failure reported as it is);
- definitions loaded with ``--load``, a node replaced with ``--replace`` or moved with ``--plug``, on a server of an
  earlier version, lose their Personas, silently.

Use 5.20.0 or later for all tools that retrieve and write back definitions, including ecFlowUI and scripts using
the Python module.

.. _persona_downgrade:

Downgrading a server that uses Personas
---------------------------------------

An older server can silently ignore Persona attributes in checkpoints and node archives. It does not use the
effective or default Persona: it launches commands under the server account.

- Stop new submissions and let running jobs finish before switching versions if their kill or status commands
  depend on Personas.
- Keep separate copies of the configuration, primary and backup checkpoints, and any needed node archives for
  recovery with ecFlow 5.20.0 or later.
- Start the older server with a compatible configuration that omits ``/ecflow/server/persona``. Before resuming
  scheduling, check that the workflow commands can run safely under the server account.
- If the server also uses Permissions attributes, see :ref:`permissions_attribute_compatibility`.

See also:

- :ref:`attr-persona`, in the definition file format;
- :ref:`server_configuration`, for the setting that enables Personas;
- :ref:`persona_deployment`, to deploy a server enabling Personas.
