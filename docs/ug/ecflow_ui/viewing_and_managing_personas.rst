.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _ecflow_ui_personas:

Viewing and managing Personas
/////////////////////////////

ecFlowUI shows the :ref:`persona <persona>` of each node, and offers the operations of the ``--persona`` command.

Viewing Personas
================

- **Tree view:** a **persona** attribute is shown below its node, with an icon (a person wearing a mask), the word
  **persona** and the account, e.g. ``persona alice``. Its tooltip gives the type and the value. Only the Persona a
  node holds itself is shown as an attribute; an inherited Persona is not.
- **Information panel** (**Info** tab): every node shows its effective Persona and the node it comes from, e.g.
  ``persona : alice (from /operations)``; the value ``<n/a>`` means that no node on its path holds a Persona. The
  panel follows the changes of the Personas of the ancestors of its node that affect what it shows.
- **Filters and search:** ``persona`` is an attribute type of the attribute filter, shown by default, and of the
  search, which finds a Persona by its value; ``has_persona`` selects the nodes that hold a **persona** of their own.

Managing Personas
=================

The context menu (right-click) offers:

- **Special > Add persona ...**, on a suite, family or task without a **persona** of its own;
- **Edit ...**, on a **persona** attribute: replaces the account;
- **Remove**, on a **persona** attribute: removes it, after a confirmation; the node then uses the Persona of its
  closest ancestor holding one, or the account of the server.

Each runs ``ecflow_client --persona``. The spaces around the name entered are removed; ecFlowUI then refuses an
invalid account name itself, giving the rule of the name, and the editor saves only a changed name. A refusal of the
server (for example, a node changed meanwhile) is reported with its reason.
