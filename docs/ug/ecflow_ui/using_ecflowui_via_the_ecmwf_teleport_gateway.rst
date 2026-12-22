.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _using_ecflowui_via_the_ecmwf_teleport_gateway:

Using ecFlowUI via the ECMWF Teleport
/////////////////////////////////////

ecFlowUI can run on an End User device to access remote servers via an SSH tunnel, with dynamic port forwarding.

.. The labels below keep the links to the sections moved to the general page

.. _dynamic-port-forwarding:
.. _authenticate-via-teleport:
.. _set-up-dynamic-port-forwarding:
.. _installing-proxychains:

First, follow the general instructions in :ref:`using_ecflow_through_a_socks_proxy`, which apply to all the ecFlow
clients, to install proxychains, authenticate via Teleport, and open the tunnel. Then, follow the instructions below,
which are specific to ecFlowUI.

.. warning::

    This requires at least ecFlow version 5.7.0, with some advanced features available only in version **5.9.0**.

.. note::

    ecFlowUI can be installed on MacOS platforms using
    :ref:`brew`, or the full ecFlow from :ref:`conda-forge`.

Run ecFlowUI via proxychains
============================

Start ecFlowUI
~~~~~~~~~~~~~~

Start ecFlowUI with the following command (when using version **>= 5.9.0**):

.. code-block:: bash

    ecflow_ui -pc4

Otherwise, use the ``-cmd`` flag:

.. code-block:: bash

    ecflow_ui -cmd proxychains4

When using the above options, ecFlowUI behaves (in terms of client/server
communication) as if it were running on the remote host, allowing
interaction with all the ecFlow servers available from that host.

Local file access via proxychains (only in version >= 5.9.0)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

ecFlowUI accesses certain local files (e.g. output and server logs in
the **Output**, **Timeline** and **Server Load** panels) directly
(standard file I/O) without using the ecFlow client-server
communication. This poses a limitation when it runs via proxychains,
because these files are only local on the remote hosts, so ecFlowUI
cannot access them. To overcome this difficulty, ecFlowUI
**version >= 5.9.0** is required and file fetching then works
automatically. The only setting that might need to change is the SOCKS
port number, which by default is assumed to be 9050. When dynamic port
forwarding and proxychains are set up with a different port number,
set it in **Tools > Preferences > Network**:

.. image:: /_static/ecflow_ui/using_ecflowui_via_the_ecmwf_teleport_gateway/image1.png
   :width: 3.33333in
   :height: 2.38095in

System server lists via proxychains (only in version >= 5.9.0)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When using ecflowUI outside ECMWF, the :ref:`system server list
files <system_server_list_files_in_ecflowui>`
are not automatically accessible and must be configured
manually. However, once this is done, they are automatically transferred
from the remote SOCKS host and loaded on each start-up. To define the
system server lists, probably the best option is to set **Tools >**
**Preferences > Server settings > System server list.** The paths
specified here have to be local paths on the remote SOCKS host.

.. image:: /_static/ecflow_ui/using_ecflowui_via_the_ecmwf_teleport_gateway/image2.png
   :width: 4.16667in
   :height: 1.91879in

Alternatively, the **ECFLOW_SYSTEM_SERVERS_LIST**
environment variable can be used to specify the very same paths.

.. note::

    The path to the system server list files for ATOS can be found
    `here <https://confluence.ecmwf.int/display/ECFLOW/The+central+ecFlow+server+list+file+on+ATOS>`__.

Comments
========

-  In case the dynamic port forwarding stops/hangs, the ecFlowUI
   loses connection to the servers, as indicated by the orange strip
   on the left and the dotted background:

   .. image:: /_static/ecflow_ui/using_ecflowui_via_the_ecmwf_teleport_gateway/image3.png
      :width: 2.08333in
      :height: 1.19454in

   If this happens, go to the terminal where the dynamic port
   forwarding was started, terminate it if it is still running, and run
   the command again. Exiting ecflowUI is not necessary; just refresh the
   servers and the connection is re-established.
