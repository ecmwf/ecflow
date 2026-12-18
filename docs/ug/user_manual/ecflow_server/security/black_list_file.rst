.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _black_list_file:

Black list file (experimental)
//////////////////////////////

This allows user commands to be authenticated via passwords.

**In ecFlow 5 this functionality is enabled by default**.

The client and the server each read a password file, located through the environment variable ECF_PASSWD; a
custom user (given by ``--user`` or ``ECF_USER``) uses the custom password file, located through ECF_CUSTOM_PASSWD.

When the variable is unset, the default files are:

.. list-table::
   :header-rows: 1

   * - Variable
     - Client
     - Server
   * - ECF_PASSWD
     - ``$HOME/.ecflowrc/ecf.passwd``
     - ``<host>.<port>.ecf.passwd``, in the directory where the server runs
   * - ECF_CUSTOM_PASSWD
     - ``$HOME/.ecflowrc/ecf.custom_passwd``
     - ``<host>.<port>.ecf.custom_passwd``, in the directory where the server runs

The format of the file is the same for both client and server.

Every user name follows the :ref:`user name model <user_names>`. A file holding a name outside the model is rejected
as a whole, naming the file, the line and the reason: the server does not start, or the reload fails and the previous
content stays in force.

.. warning::

    Is up to the user and server administrator, to **set the right
    permissions** on the file.

.. code-block:: shell
    :caption: Client side password file, for user fred

    4.5.0  # this is the version number
    # comment
    # <user> <host> <port> <passwd>
    fred machine1 3141 xydd5j
    fred machine2 3141 xydd5j
    fred machine3 3141 xydd5jggg

This format allows the same file to be used for multiple servers.

Password file of the client
===========================

The client selects the file of each variable as follows:

.. list-table::
   :header-rows: 1

   * - ECF_PASSWD or ECF_CUSTOM_PASSWD
     - File read by the client
   * - set to a path
     - that file only; a file that does not exist provides no password
   * - set to an empty value
     - none: the client uses no password; this disables the default file. The empty value is for the client only:
       a server started with it refuses to start
   * - unset
     - the default file, ``$HOME/.ecflowrc/ecf.passwd`` or ``$HOME/.ecflowrc/ecf.custom_passwd``; a default file
       that does not exist provides no password

Notes:

- The client locates the default files under the directory named by the environment variable ``HOME``, whatever its
  working directory.
- While ``HOME`` is unset, empty or a relative path, the client reads no default file, and uses no password for an
  unset variable.
- A client whose ``HOME`` names another directory than the home directory of the user, such as a process started
  under another ``HOME``, reads the default files under that ``HOME``.
- A password file that cannot be read or parsed, default or explicit, makes the command fail at once, with an error
  naming the variable and the file; an existing path that names no regular file, such as a directory, is such a
  file, except the null device, ``/dev/null``, which provides no password.
- A password given with ``--password``, or with ``set_password()`` in the C++ or Rust API, takes precedence over the
  file.

The client takes the password from the line that matches the user, and the host and port of the target server.
When the file holds no such line:

- if the target host is ``localhost``, ``127.0.0.1`` or ``::1`` (also written ``[::1]``), the client takes the
  password from the line for the host name of the local machine, with the same port, when the file holds one;
- for any other target host, the client takes no password from the file.

The client compares the host names as text: it resolves no name and reads no network interface. Any other name or
address of the local machine, such as the address of a network interface, needs a line of its own.

When neither ``--password`` nor the file provides a password, the client refuses the command of a custom user
(given by ``--user`` or ``ECF_USER``), and sends the command of the login user without a password.

For example, for the login user ``fred`` on ``machine1``, with the file above:

- ``ecflow_client --host localhost --port 3141 --stats`` uses the line ``fred machine1 3141 xydd5j``;
- ``ecflow_client --host machine4 --port 3141 --stats`` takes no password from the file, as the file holds no line
  for ``machine4``.

Password file of the server
===========================

.. code-block:: shell
    :caption: Example server password file, running on machine1 and port 3141

    4.5.0
    user1 machine1 3141 sdfrg
    user2 machine1 3141 ssdft
    fred  machine1 3141 xydd5j

The password file for the server must contain at **least one** user that
matches the host and port of the server, otherwise, an error is issued,
and the server can not be started.

Every client user command sends the password to the server. The server
will then compare the password for the user with its own. If it matches,
the command is authenticated, otherwise, the command fails. 

If the password is set on the server, but not on a client, then that
user will be denied all access.

A server without a password file rejects a user command that carries a password. A password file of the client,
the default file included, therefore lists only the servers that require a password.

The password file can be reloaded to add/remove users. The request is
authenticated as any other, and requires the role ``x`` at the server
when the server uses :ref:`Permissions attributes <permissions_attribute>`,
or write access at the server (``/``) when it uses a
:ref:`white list <ecflow_white_list_file>`:

.. code-block:: shell
   :caption: Reload password file, after adding/removing user

    ecflow_client --reloadpasswdfile


.. warning::

    Although the password file can be re-loaded, its file location can
    not be changed.

The password on a change of server
==================================

A client that addresses several servers in turn, such as a Python ``Client`` calling ``set_host_port()``:

- looks up the password from the password file again for each new host and port, so that each server receives the
  password listed for it;
- sends a password given by ``--password``, or by ``set_password()`` in the C++ or Rust API, to every server addressed
  afterwards, until it is replaced or, through ``set_user_name()``, a user name is set, even the same one.

The same applies when the client moves to the next host of ``ECF_HOSTFILE``. A custom user without a password for
the next host makes the command fail on that host, without trying the hosts after it.

A long-running client, such as a Python ``Client``, also observes a later change of ``ECF_PASSWD`` or
``ECF_CUSTOM_PASSWD`` in its environment: a password read from a file is dropped when the variable selects another file,
or none.
