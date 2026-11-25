.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

ecflow.Persona
//////////////


.. py:class:: Persona
   :module: ecflow

   Bases: :py:class:`~pybind11_builtins.pybind11_object`

The Persona of a node: the account of the operating system under which a server enabling Personas runs
the job, kill and status commands of the node (ECF_JOB_CMD, ECF_KILL_CMD and ECF_STATUS_CMD).

A node holds at most one Persona. A node without one has the Persona of its closest ancestor holding one,
up to the suite (its effective Persona); a node with no Persona on its path has none, and its commands run
as the server account. An alias cannot hold a Persona: it uses the Persona of its task.

Constructor::

   Persona(user)
      string user: the name of an account, of 1 to 32 letters, digits, '.', '_' or '-', not starting
                   with '-' and not made of digits only; any other value raises RuntimeError

Usage:

.. code-block:: python

   suite = Suite('s', Persona('alice'))
   family = suite.add_family('f')
   family.add_persona(Persona('bob'))
   task = family.add_task('t')
   assert task.get_persona() is None
   assert task.get_effective_persona() == Persona('bob')
   assert task.get_effective_persona_origin() == '/s/f'


.. py:method:: Persona.user(self: ecflow.Persona) -> str
   :module: ecflow

The name of the account
