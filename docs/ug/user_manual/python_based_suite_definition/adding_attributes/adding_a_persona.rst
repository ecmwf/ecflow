.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _adding_a_persona:

Adding a Persona
////////////////

The following show alternative styles of adding a :ref:`persona <persona>`. They produce the same definition: the
Persona of the suite is ``alice``, and that of the task ``t2`` is ``bob``. On a server enabling Personas, on Linux, the
job, kill and status commands of the suite then run as ``alice``, except those of ``t2``, which run as ``bob``; on any
other server, they all run as the account of the server (see :ref:`server_configuration` for the setting). Adding a
Persona to a definition does not by itself change the account that runs its commands.

.. code-block:: python

  defs = Defs()
  suite = defs.add_suite("s1").add_persona(Persona("alice"))
  suite.add_task("t1")
  suite.add_task("t2").add_persona("bob")

.. code-block:: python

  defs = Defs(
      Suite("s1", Persona("alice"),
        Task("t1"),
        Task("t2", Persona("bob"))))

The Persona of a node, its effective Persona and the node holding it are read with ``get_persona``,
``get_effective_persona`` and ``get_effective_persona_origin``:

.. code-block:: python

  t1 = defs.find_abs_node("/s1/t1")
  assert t1.get_persona() is None
  assert t1.get_effective_persona() == Persona("alice")
  assert t1.get_effective_persona_origin() == "/s1"

On a server, the Persona of a node is created, read, updated and removed with ``Client.persona``:

.. code-block:: python

  ci = Client()
  ci.persona("create", "/s1/t1", "carol")
  print(ci.persona("read", "/s1/t1"))
  ci.persona("remove", "/s1/t1")
