.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _text_based_def_mirror:

mirror
//////

This defines a :term:`mirror` attribute, which synchronizes the status of a
:term:`node` between a local and a remote ecFlow server. The options defining
the attribute can be provided in any order.

.. important::

   A :term:`mirror` attribute and an :term:`aviso` attribute cannot coexist: a node with a :term:`mirror`
   attribute takes its state from the remote node, which a release by an Aviso notification would contradict.
   A :term:`suite definition` or a :term:`check point` holding both on the same node fails to load, and the
   Alter command and the Python API refuse to add one to a node that has the other.

The :term:`mirror` attribute is defined by the coordinates to the remote :term:`node` to be mirrored, including the
remote :term:`node` path, the remote host name, the remote port number; and the polling interval in seconds.
Furthermore, the option :code:`--ssl` enables the use of a Secure connection and the option :code:`--auth` can be used
to provide the authentication credentials for the remote ecFlow server.

.. code-block:: shell

    task t1
      mirror --name A --remote_path /s/f/tA --remote_host host --remote_port 3141 --polling 300 --ssl --auth /path/to/auth.json

    task t2
      aviso --name B --remote_path /s/f/tB
        # when not provided, the following default options are used
        #     --remote_host %ECF_MIRROR_REMOTE_HOST%
        #     --remote_port %ECF_MIRROR_REMOTE_PORT%
        #     --polling %ECF_MIRROR_POLLING%
        #     --auth %ECF_MIRROR_AUTH%


By default, the :term:`mirror` attribute will not propagate the state of the remote :term:`node` to the local node tree,
and only the actual associated local :term:`node` will see its state updated.
The option :code:`--propagate` can be used to enable the propagation of the remote :term:`node` state to the local node
tree.

.. code-block:: shell

    task t1
      mirror --name A --remote_path /s/f/tA --remote_host host --remote_port 3141 --polling 300 --propagate


.. note::
   The ``--polling`` value (in seconds) controls how often the local ecFlow
   server contacts the remote server. Lower values reduce latency but
   have impact on the remote server as the network traffic increases.
   A value of 300 seconds is considered suitable for most cases, and a minimum
   of 60 seconds being imposed to avoid overloading the remote server.

The Authentication credentials, provided via option :code:`--auth`, are
provided in a `JSON` file with the following content:

.. code-block:: json

    {
      "url": "http://host.int:1234",
      "username": "user",
      "password": "************",
      "email": "user@host.int"
    }

Password of the remote server
=============================

The local ecFlow server contacts the remote server through a client of its own, which runs in the server process.
That client takes its password as follows:

- When the :code:`--auth` file provides a non-empty password, the client uses that password and reads no password
  file.
- Otherwise, the client looks the password up in a client password file, as any ecFlow client does (see
  :ref:`black_list_file`, which also describes how the entry is matched to the remote host and port):

  - When the :code:`--auth` file provides a non-empty user name with an empty password (:code:`"password": ""`),
    the client looks up that user in the custom password file (ECF_CUSTOM_PASSWD).
  - When the :code:`--auth` file provides no user name, and ECF_USER is set to a non-empty value for the local
    server, the client looks up that user in the custom password file (ECF_CUSTOM_PASSWD).
  - Otherwise, the client looks up the login name of the account running the local server in the password file
    (ECF_PASSWD).

Notes:

- The :code:`--auth` file provides a user name and a password only when it holds both the :code:`"username"` and
  the :code:`"password"` keys; either key alone is not used.
- An empty user name in the :code:`--auth` file leaves the user of the client unchanged: the value of ECF_USER,
  when it is set to a non-empty value for the local server, else the login name of the account running the
  server.
- The client encrypts the password of the :code:`--auth` file with the user name of the file. Give a non-empty user
  name together with a password: with an empty user name, the password is not encrypted for the user of the
  client, and each synchronisation of the :term:`mirror` fails.
- The client takes ECF_PASSWD, ECF_CUSTOM_PASSWD, ECF_USER and ``HOME`` from the process environment of the local
  server; a value set only in a configuration file of the server, such as :code:`server_environment.cfg`, is not
  seen by the client.
- The client reads the file named by ECF_PASSWD or ECF_CUSTOM_PASSWD as given; a relative path is resolved against
  the working directory of the server, which is ECF_HOME. Unlike the server, the client adds no host and port
  prefix to the bare names ``ecf.passwd`` and ``ecf.custom_passwd``: with such a name, the client and the server
  read different files.
- While the variable is unset, the client reads the default file, ``$HOME/.ecflowrc/ecf.passwd`` or
  ``$HOME/.ecflowrc/ecf.custom_passwd``, under the ``HOME`` of the local server, when ``HOME`` is an absolute path
  and the file exists.
- A password file that cannot be read or parsed makes each synchronisation of the :term:`mirror` fail, with an error
  naming the variable and the file.
- The local server refuses to start with an empty ECF_PASSWD or ECF_CUSTOM_PASSWD, so an empty value cannot keep
  the client of a :term:`mirror` from reading a default file. A password in the :code:`--auth` file does, as do
  the other conditions of :ref:`black_list_file` under which the client reads no file.
