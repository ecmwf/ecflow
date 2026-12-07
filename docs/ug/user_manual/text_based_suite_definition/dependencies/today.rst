.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _text_based_def_today:

today
/////

Like :ref:`time`, but " **today"** does not wrap to tomorrow. For a
single time, if the suite's begin time is past the time given for the
"today" command, the node is free to run (as far as the time dependency
is concerned). A series of times behaves like the corresponding
:ref:`time` series: each time is matched on the day, and the times
already past are skipped. See :ref:`time_series_across_midnight` for
the behaviour of a series across midnight, and the effect of the user
commands on it.

.. code-block:: shell

    today 3:00              # today at 3:00
    today 10:00 20:00 01:00 # every hour from 10am to 8pm

This is useful when you have early morning time-dependency, but you want
repeat the suite in the afternoon. Otherwise the node would wait till
the next morning to run.
