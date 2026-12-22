.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _using_ecflow_through_a_socks_proxy:

Using ecFlow through ECMWF Teleport/SOCKS proxy
///////////////////////////////////////////////

An ecFlow server that is only reachable from a remote host (e.g. a login node at ECMWF) can be contacted from an End
User device through an SSH tunnel with dynamic port forwarding, which acts as a SOCKS proxy.

The ecFlow clients do not use the SOCKS protocol themselves. The tool
`proxychains <https://github.com/rofl0r/proxychains-ng>`__ redirects their connections to the proxy, and works with:

- the command line client, ``ecflow_client``;
- Python scripts that use ``ecflow.Client``;
- ecFlowUI, for which :ref:`using_ecflowui_via_the_ecmwf_teleport_gateway` gives specific instructions.

Supported platforms
===================

The support depends on the platform, and on the protocol used to contact the ecFlow server:

.. list-table::
   :header-rows: 1

   * - Platform
     - TCP/IP, with or without SSL
     - HTTP and HTTPS
   * - macOS
     - Supported
     - Supported
   * - Linux, version **>= 5.20.0**
     - Supported
     - Supported
   * - Linux, earlier versions
     - **Not supported**
     - Supported

With the earlier versions on Linux, proxychains reports a successful connection to a TCP/IP server, but the request
then times out.

Installing proxychains
======================

Install proxychains on the End User device:

- on macOS, with ``brew install proxychains-ng``;
- on Linux, with the package manager of the distribution (e.g. ``apt install proxychains4`` on Debian and Ubuntu).

Authenticating via Teleport
===========================

To reach the hosts at ECMWF, first authenticate via
`Teleport <https://confluence.ecmwf.int/display/UDOC/Teleport+SSH+Access>`__ on the End User device, configured as
described in the ECMWF User Documentation. This step is not necessary for a host that accepts SSH connections directly.

Opening the tunnel
==================

Start dynamic port forwarding to a host from which the ecFlow server is reachable. Assuming the target host is
``hpc-login``, type the following command in a terminal:

.. code-block:: bash

   ssh -v -C -N -D 9050 <user>@hpc-login
       # -v enables verbose output
       # -C enables data compression
       # -N disables opening a shell on the remote host
       # -D 9050 enables dynamic port forwarding on local port 9050
       # Adjust `<user>` to match the username on the remote host

The command must be kept running for as long as the server is used. Keeping it in the foreground is recommended, so
that its status can be monitored. If the port forwarding stops or hangs, terminate the command, if it is still running,
and run it again.

Port 9050 is the default of proxychains. To use another port, create a configuration file, and give it to proxychains
with the option ``-f <file>``:

.. code-block:: text

   strict_chain
   proxy_dns

   [ProxyList]
   socks5 127.0.0.1 <port>

Running the clients
===================

Place ``proxychains4`` before the command to run. The host is the name of the ecFlow server, as known on the remote
host: with the option ``proxy_dns``, enabled by default, the name is resolved at the remote end of the tunnel.

Command line client:

.. code-block:: bash

   proxychains4 -q ecflow_client --host <host> --port <port> --ping
       # -q disables the messages of proxychains

Python script, without any change to the script:

.. code-block:: bash

   proxychains4 -q python3 my_script.py

.. code-block:: python
   :caption: my_script.py

   import ecflow

   client = ecflow.Client("<host>", <port>)
   client.ping()

.. note::

    On macOS, proxychains has no effect on the programs provided by the system, such as ``/usr/bin/python3``. Use a
    Python installed by other means, such as Homebrew or conda.

ecFlowUI has a dedicated option:

.. code-block:: bash

   ecflow_ui -pc4

Troubleshooting
===============

Run the command without the option ``-q``, so that proxychains reports each connection in a line starting with the
type of chain (e.g. ``Strict chain``):

- a line ending in ``OK`` shows that the connection to the server was established through the proxy;
- a line ending otherwise (e.g. in ``timeout``) shows that the tunnel is not running, or that the server cannot be
  reached from the remote host;
- the absence of such a line shows that proxychains has no effect on the program (see the note above).
