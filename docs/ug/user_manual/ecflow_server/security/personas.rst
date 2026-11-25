.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _persona_deployment:

Running commands as Personas
////////////////////////////

A server enabling Personas runs the job, kill and status commands of each node (``ECF_JOB_CMD``, ``ECF_KILL_CMD`` and
``ECF_STATUS_CMD``), and the commands producing its script (``ECF_FETCH`` and ``ECF_SCRIPT_CMD``), as the OS account
named by its effective :ref:`Persona <persona>`, rather than as the account running the server. With a **default
Persona**, the commands of the nodes without one run as an account of their own too, so that no command a node
defines runs as the server account. This page explains on which platforms this works, how to deploy such a server, and what it does
not protect against.

.. note::

   Commands run as a Persona on Linux only: on any other platform, a server enabling Personas refuses to start, and
   a Persona has no effect on the account that runs commands.

A Persona is a mechanism, not a boundary between users. Anyone who may change a node may name any account as its
Persona; the isolation between users rests on the authorisation of the server and on the deployment described here
(see `Accepted risks`_).

Platforms
=========

**Linux** is the only platform on which commands run as Personas. The server runs under a dedicated account that is
not ``root``, holding the capabilities ``CAP_SETUID`` and ``CAP_SETGID``.

**Every other platform, macOS included:**

- with Personas enabled, the server refuses to start, and says why on its standard error;
- with Personas disabled, the default, Personas are stored in the definitions and checkpoints, synchronised to the
  clients, shown and managed by every client (``ecflow_client``, the Python module, ecFlowUI, the REST API and the Rust
  client), and every command runs as the server account.

**Developing on macOS.** To run commands as Personas while developing on macOS, run the server in a Linux container,
for example with Docker, as described in `A server in a container`_. Keep the job and output trees inside the
container or on a volume of the container engine, not on a directory of the macOS host mounted into the container
(see `Storage`_).

Enabling Personas
=================

Personas are enabled by one setting of ``<host>.<port>.ecf.cfg`` (see :ref:`server_configuration_file`), available
in no environment variable and no command-line option:

.. code-block:: json

    {
      "version": 1,
      "ecflow": {
        "server": {
          "persona": { "enabled": true }
        }
      }
    }

At start-up, with Personas enabled, the server refuses to start, with the reason on its standard error and a non-zero
exit status, when:

- the platform is not Linux;
- any of its user ids or group ids is ``0``, or its real, effective and saved ids differ;
- it does not hold ``CAP_SETUID`` and ``CAP_SETGID``, or still holds ambient or inheritable capabilities once it has
  cleared them;
- its executable belongs to another account than ``root`` and the server account, or is set-user-ID or set-group-ID,
  or carries file capabilities while another account can execute it or it has an access control list.

The start-up log, and the reply to ``--stats``, then state that Personas are enabled.

The default Persona
-------------------

A second setting of the same block names the **default Persona**, the account under which the commands of a node
without an effective Persona run:

.. code-block:: json

    {
      "version": 1,
      "ecflow": {
        "server": {
          "persona": { "enabled": true, "default": "ecflow-default" }
        }
      }
    }

Without it, those commands run as the server account. It is meant for an account of its own, without login and with
a group of its own, such as ``ecflow-default``. The server refuses to start, with the reason on its standard error and
a non-zero exit status, when the default Persona is set while Personas are disabled, when it does not have the syntax
of a Persona, or when its account is unknown, is ``root`` or the server account, or has the real or effective group or
a supplementary group of the server among its groups. Each command run as the default looks the account up again, as
for any Persona: an account removed later makes its commands fail.

A node whose effective Persona cannot be used (an unknown account, for example) is refused as before, never run as the
default Persona. The default Persona belongs to the server, not to the definitions: the Persona of a node, read by
``--persona read`` and shown by every client, is unchanged, ``<n/a>`` without one. The start-up log and ``--stats``
name the default Persona.

The accounts
============

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Account
     - Role
   * - The server account (e.g. ``ecflow``)
     - Runs ``ecflow_server``, holding the capabilities to change identity. Never ``root``. The server refuses to run
       a command as a Persona naming it, or naming ``root``.
   * - The Personas (e.g. ``alice``, ``bob``)
     - Run the job, kill and status commands of their nodes, and their ``ECF_FETCH`` and ``ECF_SCRIPT_CMD``. Each is
       an account of the host of the server, with its primary and supplementary groups as the account database lists
       them.
   * - The default Persona (e.g. ``ecflow-default``), optional
     - Runs the commands of every node without an effective Persona. An account without login
       (``/usr/sbin/nologin``), with a group of its own, in no group of the server. Its commands, of every node
       without a Persona, share its identity, and so its files.

Choosing these accounts is a decision of the deployment:

- No Persona may be a member of a group of the server account: a command run as the Persona would otherwise reach the
  files of the server through that group. The server checks it for the default Persona, at start-up; for the other
  Personas, it is left to the deployment.
- A Persona is checked when a command runs, not when it is set: the account must then exist, and must be neither
  ``root`` nor the server account, or the command does not run (a job is aborted, with the reason; a kill or a status
  command sets its flag, and the reason is logged).

Granting the capabilities
=========================

The capabilities ``CAP_SETUID`` and ``CAP_SETGID``, and no other, are granted to the server process, not to its
executable. File capabilities on an executable that other accounts can run would let any of them start a server, or
any program, that changes identity at will. The server refuses to start from such an executable, and the commands it
runs cannot gain file capabilities (they run with ``no_new_privs``), but other processes of the host can.

- **systemd:** ``AmbientCapabilities=``, in the unit of the server, with the executable installed by the administrator
  and the configuration in a directory that the server account cannot write (see `The installation`_):

  .. code-block:: ini

      [Service]
      User=ecflow
      Group=ecflow
      UMask=0022
      AmbientCapabilities=CAP_SETUID CAP_SETGID
      CapabilityBoundingSet=CAP_SETUID CAP_SETGID
      WorkingDirectory=/etc/ecflow
      Environment=ECF_HOME=/var/lib/ecflow ECF_CHECK=private/ecf.check ECF_CHECKOLD=private/ecf.check.b
      Environment=ECF_LOG=private/ecf.log
      ExecStart=/usr/bin/ecflow_server --port=3141

- **A container:** ambient capabilities given to the process when starting it, e.g. with ``setpriv``, as in `A server
  in a container`_.

- **A private copy of the executable**, only where ambient capabilities cannot be given: file capabilities on a copy of
  ``ecflow_server`` that only the server account can execute, owned by it, of mode ``0700`` and without an access
  control list:

  .. code-block:: bash

      install -o ecflow -g ecflow -m 0700 /usr/bin/ecflow_server /var/lib/ecflow/private/ecflow_server
      setcap cap_setuid,cap_setgid=p /var/lib/ecflow/private/ecflow_server

  Owned by the server account, this copy is writable by it, so a command running as the server account (which any node
  without a Persona provides, unless a default Persona is configured) can change or replace it. Linux then removes its file capabilities, which the server
  account cannot set again (that takes ``CAP_SETFCAP``): the server refuses to start at the next start, rather than
  running the changed code with the capabilities. Never set the capabilities again automatically, for example in the
  script starting the server: that would grant them to whatever code the server account left in the file. The two ways
  above avoid the question.

The server raises the two capabilities when it starts, clears its ambient and inheritable capabilities, and sets
``no_new_privs`` on itself. Every command it spawns runs without any capability, whether as a Persona or as the server
account.

What runs as a Persona
======================

With Personas enabled, the job, kill and status commands of a task or an alias, and its ``ECF_FETCH`` and
``ECF_SCRIPT_CMD``, run as its effective Persona, otherwise as the default Persona when one is configured:

- with the user id, primary group and supplementary groups of the account, which they cannot change back;
- with no capability, and with ``no_new_privs``: setuid tools, such as ``sudo``, ``su`` or ``ssh-keysign``, are
  unavailable to them, as to every command the server runs;
- with the environment of the server, except ``HOME``, ``USER``, ``LOGNAME`` and ``SHELL``, taken from the account;
- in the working directory of the server, with the same standard streams, signal mask and signal dispositions as the
  commands run as the server account (standard input from ``/dev/null``; the output as directed by the command, e.g.
  by ``ECF_JOB_CMD`` to ``ECF_JOBOUT``);
- for ``ECF_FETCH`` and ``ECF_SCRIPT_CMD``, their standard output is read by the server, as the script, include or
  manual it produces, and their standard error is ``/dev/null``; the server waits for their end, without a bound, as
  without Personas.

The kill and status commands run as the effective Persona at the time they are run, which may differ from the one the
job was submitted under.

Everything else remains under the server account:

- without a default Persona, the commands of tasks without an effective Persona, ``ECF_FETCH`` and ``ECF_SCRIPT_CMD``
  included (without capabilities, and with ``no_new_privs``);
- the credentials of Mirror and Aviso attributes, read by the server;
- the file accesses of the server: it reads the scripts and includes, writes the job files (``ECF_JOB``) and the
  ``.usr`` and ``.man`` files of an edited script, and reads the outputs returned by ``--file`` (``ECF_JOBOUT``,
  ``.kill``, ``.stat``).

The files
=========

Commands running as Personas and the server running as its own account share files:

- **Job files** are written by the server account, with mode ``0755``; their directories must be readable and
  searchable by every Persona, so that the Persona can run its job.
- **Outputs** are written by the jobs, as their Personas; their directories must be writable by the Personas. The
  server does not create them: create them beforehand, for example one per suite, owned by its Persona; a missing
  directory makes the job fail. The outputs must be readable by the server account, so that ``--file`` and the views
  of ecFlowUI can return them.
- **The working directory of the server**, its ``ECF_HOME``, to which it changes at start-up, must be searchable by
  every Persona: every command starts in it.
- An output left at the same path by an earlier Persona can make the next job of another Persona fail.

The files of the server
-----------------------

The files private to the server are kept outside the job and output trees, where no Persona can write or read them.
The server requires its ``ECF_HOME`` to be writable by its account, and changes to it at start-up, so that it is also
the working directory of the commands, which every Persona must be able to search. Use a subdirectory of mode ``0700``,
e.g. ``/var/lib/ecflow/private``, named by the variables of the files:

- the checkpoint and its backup (``ECF_CHECK``, ``ECF_CHECKOLD``), which the server trusts, Personas included;
- the log (``ECF_LOG``);
- the password files (``ECF_PASSWD``, ``ECF_CUSTOM_PASSWD``) and the white list (``ECF_LISTS``).

This keeps commands run as Personas away from them. It cannot stop a user who may change a node from naming such a
file directly in a variable (``ECF_JOB``, ``ECF_JOBOUT``, ``ECF_SCRIPT``), which the server then writes or reads as its
own account (see `Accepted risks`_).

The installation
----------------

The installation of the server (its executable, its libraries, its unit file and its configuration) must not be
writable by the server account: a command run as the server account, which any node without a Persona provides when no
default Persona is configured, could otherwise change the code that runs with the capabilities, or the configuration,
at the next start; the file accesses of the server itself (see `Accepted risks`_) remain either way. In particular:

- the executable and its libraries are installed by the administrator, e.g. owned by ``root`` with mode ``0755``;
- ``<host>.<port>.ecf.cfg`` is read from the directory the server starts in, before it changes to ``ECF_HOME``, which
  the server account can write: start the server in a directory it cannot write, e.g. ``/etc/ecflow``, owned by
  ``root``, holding the file with mode ``0640``, owned by ``root`` and the group of the server account.

The umask
---------

The server creates the directories of the job files with its umask, and the commands inherit it, so that it decides
the modes of the outputs. A umask that removes permissions from others, such as ``077``, makes the job directories
unsearchable by the Personas and the outputs unreadable by the server. Start the server with an explicit umask that
keeps them readable, such as ``022`` (``UMask=0022`` with systemd), or provide the permissions otherwise, e.g. by
access control lists inherited from the roots of the trees.

Two layouts of the job tree
---------------------------

The default status command, ``ps --pid %ECF_RID% -f > %ECF_JOB%.stat 2>&1``, writes next to the job file, as does a
site kill command that writes ``%ECF_JOB%.kill`` (the default kill command, ``kill -15 %ECF_RID%``, writes nothing);
``--file stat`` and ``--file kill`` read these files back. Running as Personas, these commands need to write the
directories of the job files. Choose one of two layouts:

.. list-table::
   :header-rows: 1
   :widths: 50 50

   * - Job directories writable by the Personas
     - Job directories writable by the server account only
   * - The default status command, and a kill command writing next to the job file, work, and ``--file stat`` and
       ``--file kill`` return their files.
     - The outputs are directed by ``ECF_OUT`` to a separate tree, writable by the Personas, and the status and kill
       commands write elsewhere, or nothing.
   * - A Persona can plant links next to its job files, through which the server, writing the next job file or
       reading back a file, reaches a file of the server account.
     - ``--file stat`` and ``--file kill``, and their views in ecFlowUI, fail with an error, as the files they open do
       not exist.

The second layout keeps the job tree out of the reach of the Personas; the first is simpler, at the cost of the links
it allows.

Storage
-------

The isolation between accounts relies on the file system enforcing the owners and modes of files and directories.
Keep the job and output trees, and the files of the server, on a file system that enforces them: a local file system
(e.g. ext4 or xfs), or NFS with the same user and group ids on every host. Avoid:

- SMB/CIFS shares without the Unix extensions, which show one owner and mode for every file;
- object stores mounted with FUSE;
- directories of a macOS or Windows host mounted into a container by Docker Desktop, which show modes without
  enforcing them: the isolation between accounts then silently disappears.

The environment of the server
-----------------------------

Commands run as Personas receive the environment of the server. Keep secrets (tokens, passwords, keys) out of it: any
value in it is readable by every Persona.

A server in a container
=======================

The following prepares a Linux container (or host), as ``root``, with the server account ``ecflow``, the Persona
``alice`` and the default Persona ``ecflow-default``, then starts a server enabling Personas under the server account,
with the capabilities given to the process:

.. code-block:: bash

    useradd --create-home --user-group ecflow
    useradd --create-home --user-group alice
    useradd --system --user-group --shell /usr/sbin/nologin --home-dir /nonexistent --no-create-home ecflow-default

    # The installation, not writable by the server account
    install -o root -g root -m 0755 "$(command -v ecflow_server)" /usr/local/bin/ecflow_server

    # The configuration, in the directory the server starts in, readable by the server only
    install -d -o root -g root -m 0755 /etc/ecflow
    echo '{"version": 1, "ecflow": {"server": {"persona": {"enabled": true, "default": "ecflow-default"}}}}' \
        > "/etc/ecflow/$(hostname).3141.ecf.cfg"
    chown root:ecflow "/etc/ecflow/$(hostname).3141.ecf.cfg"
    chmod 0640 "/etc/ecflow/$(hostname).3141.ecf.cfg"

    # ECF_HOME of the server: searchable by the Personas; its private files in private/
    install -d -o ecflow -g ecflow -m 0711 /var/lib/ecflow
    install -d -o ecflow -g ecflow -m 0700 /var/lib/ecflow/private

    # The job files, written by the server account only; the outputs, written by the Personas
    install -d -o ecflow -g ecflow -m 0755 /srv/ecflow-jobs
    install -d -o root -g root -m 1777 /srv/ecflow-out

    # The server, under the server account, with ambient capabilities and an explicit umask
    cd /etc/ecflow
    setpriv --reuid=ecflow --regid=ecflow --init-groups --inh-caps=+setuid,+setgid --ambient-caps=+setuid,+setgid \
        sh -c 'umask 022; exec env ECF_HOME=/var/lib/ecflow ECF_CHECK=private/ecf.check ECF_CHECKOLD=private/ecf.check.b \
            ECF_LOG=private/ecf.log /usr/local/bin/ecflow_server --port=3141' > /var/lib/ecflow/private/server.out 2>&1 &

A suite then names its Persona, its job tree, its outputs and its scripts. As ``root``, the output directory of the
suite is created for its Persona beforehand, and the script of the task is installed where the server, as its own
account, can read it:

.. code-block:: bash

    install -d -o alice -g alice -m 0755 /srv/ecflow-out/s
    install -d -o root -g root -m 0755 /srv/ecflow-files
    echo 'id -un' > /srv/ecflow-files/t.ecf
    chmod 0644 /srv/ecflow-files/t.ecf
    printf '%s\n' 'suite s' '  persona alice' '  edit ECF_HOME /srv/ecflow-jobs' '  edit ECF_OUT /srv/ecflow-out' \
        '  edit ECF_FILES /srv/ecflow-files' '  task t' 'endsuite' > /srv/ecflow-files/s.def
    chmod 0644 /srv/ecflow-files/s.def

The suite reads:

.. code-block:: shell

    suite s
      persona alice
      edit ECF_HOME /srv/ecflow-jobs
      edit ECF_OUT /srv/ecflow-out
      edit ECF_FILES /srv/ecflow-files
      task t
    endsuite

Any account then waits, at most 30 seconds, for the server to answer, then loads the suite, restarts the server (which
starts halted) and begins the suite, each step only once the previous one succeeded. When the server does not answer in
time, ``/var/lib/ecflow/private/server.out``, which ``root`` can read, tells whether it failed to start:

.. code-block:: bash

    export ECF_HOST=localhost ECF_PORT=3141
    timeout 30 sh -c 'until ecflow_client --ping > /dev/null 2>&1; do sleep 1; done' &&
        ecflow_client --load=/srv/ecflow-files/s.def &&
        ecflow_client --restart &&
        ecflow_client --begin=s

The job of ``/s/t`` then runs as ``alice``, its output belongs to ``alice``, and ``--file /s/t jobout`` returns it
(a task without a Persona would run as ``ecflow-default``, which ``--stats`` names);
``alice`` can neither list ``/var/lib/ecflow``, nor read the files in ``private``, nor the configuration; the server
account can write neither its executable nor its configuration. This is the second layout above: ``--file stat`` fails.
With Docker, ``CAP_SETUID`` and ``CAP_SETGID`` are in the default capabilities of a container, as ``setpriv`` needs.

Accepted risks
==============

These risks are known and accepted:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Risk
     - Consequence
   * - Any account, by a user who may change a node
     - Anyone with write access to a node can make its commands run as any account other than ``root`` and the server
       account, by setting its Persona. Restrict write access accordingly.
   * - The server account, by a node without a Persona, without a default Persona
     - Without a default Persona, anyone with write access to a node can run commands as the server account, by leaving
       the node without a Persona. Such commands can read and change the files of the server, its checkpoint included
       (and so set Personas indirectly), read its password files (and so act as any ecFlow user), stop or signal the
       server, and, where its installation is writable by the server account, run code with its capabilities at its
       next start. A default Persona removes this risk.
   * - The default Persona, shared
     - The commands of every node without a Persona run as the same default account: each can read and change the
       files that the others leave as that account. Give a Persona to every node whose files matter.
   * - ``ECF_PASS`` in the job file
     - The job file, written with mode ``0755``, holds ``ECF_PASS`` and is readable by every account.
   * - A change of Persona while a job runs
     - Its kill and status commands can fail, or run as the new Persona against the process id reported by the job;
       a zombie of a task whose Persona has changed is killed as the new Persona; an output left by the earlier Persona
       can make the next job fail.
   * - Token users of the REST API
     - Requests made with a token reach the server as the account of the REST service: every token holder can set
       any Persona that this account can set.
   * - File accesses of the server
     - The server reads and writes files as its own account at paths derived from node variables, and through links
       planted in directories that a Persona can write. A user who may change a node can direct these reads and writes
       at files of the server account, with content of the user's choosing. The deployment narrows this, but cannot
       constrain the variables: the remaining risk equals that of a node without a Persona.
   * - The environment of the server
     - Every value in the environment of the server, a secret included, is readable by every Persona.
