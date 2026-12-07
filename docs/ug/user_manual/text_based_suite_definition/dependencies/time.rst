.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

.. _text_based_def_time:

time
////

This defines a time dependency for a node. Time is expressed in the
format **[h]h:mm** . Only numeric values are allowed. There can be
multiple time dependencies for a node, but overlapping times may cause
unexpected results.

.. note::

  Long running Tasks might overrun the next execution slot, and when this happens the execution automatically skips
  to the following slot.

  For a series of absolute times, a run that starts before midnight and completes after it is not requeued by the
  series into the slots of the new day, unless the user intervenes. See :ref:`time_series_across_midnight`.

  To avoid overruning execution slots, instead of a :code:`time` dependency consider specifyting a time-based trigger.
  See :ref:`tutorial-time-triggers` for details.


To define a series of times, specify the start time, end time and a time
increment.

If the start time begins with \`+', times are relative to the beginning
of the suite or, in repeated families, relative to the beginning of the
repeated family.

If relative times are being used, the end time is also relative.

.. code-block:: shell

    time 15:00              # at 15:00
    time 10:00 20:00 01:00  # every hour from 10am to 8pm
    time +00:01             # one minute after the suite begins, or one minute after re-queue in the presence of Repeat.
    time +00:10 01:00 00:05 # 10-60 min after begin/re-queue, every 5 min

There is no direct way to specify that a node should be submitted on
different days at different times. To get a task to run at two specific
times you can use two separate time commands.

.. code-block:: shell

    task t1
        time 15:00 # run at 15:00
        time 19:00 # also run at 19:00

.. warning::

    Beware that tasks using a :code:`time` dependency may cause the Suite to cycle on fast systems.

    If a task takes less than a minute to run then there is a possibility that the trigger will still be
    valid once the suite has cycled.

    Avoid this by ensuring that such tasks take longer than one minute to run (e.g. using the :code:`sleep` command).


.. _time_series_across_midnight:

Time series across midnight
---------------------------

A series of absolute times (e.g. :code:`time 10:00 20:00 01:00`) restarts from its first time slot every day.
A node that completes is requeued to the next time slot of the series, if any is left on the day. To keep a run
that started before midnight from being requeued into the series of the new day, the series holds the requeue of
such a run; the node then stays complete until it is requeued, for example by a parent :term:`repeat`. The same
rules apply to :term:`today`. Series of relative times (e.g. :code:`time +00:10 01:00 00:05`) do not depend on
the time of day, and are not affected by midnight.

At each midnight, the state of the node decides whether its run is held:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - State of the node at midnight
     - Requeue of the run
   * - :term:`queued`, with no job started since its last requeue (it waits, e.g. for a :code:`day`, a
       :code:`date`, or the first time slot of the new day)
     - not held: the whole series of the new day runs
   * - :term:`submitted` or :term:`active` with a local job, or a family with a local task below it submitted or
       active (a family active only through a mirrored task waits)
     - held, until the node is requeued or the user intervenes (see below)
   * - :term:`queued`, after a job of the node, or of a task below the family, started since its last requeue
       (a family whose run has started)
     - held, likewise
   * - any other state, e.g. :term:`aborted` or :term:`complete`
     - held only when the run completes earlier in the day than the last requeue of the node (or the last command
       of the user below); a job retried by the server (:term:`ECF_TRIES`) after midnight is treated likewise

The commands of the user start a new run of the node, and release a run held across midnight. They differ in
their handling of the next time slot:

.. list-table::
   :header-rows: 1
   :widths: 24 38 38

   * - Command
     - Job and next time slot
     - Run across midnight
   * - :code:`--run` (*Execute* in ecFlowUI)
     - a job starts at once; it stands for the next time slot, which advances by one slot
     - starts anew, and is held only if the job started by the command is itself in progress at the next
       midnight; without the force option, a task already submitted or active is not run again, and keeps its run,
       as does a family with such a task below it (use :code:`--run force <path>`, or :code:`--requeue=force`, to
       restart it)
   * - :code:`--force complete`
     - no job runs; the next time slot advances by one slot, as for :code:`--run`
     - as a run that completes at once: not held; the series continues with its next time slot. A node already
       complete stays complete, and is not requeued (its next time slot still advances): use
       :code:`--force queued` or :code:`--requeue` instead
   * - :code:`--force queued` (*Rerun* in ecFlowUI)
     - the next time slot is unchanged; if the time dependency is still free (its time slot matched before the
       previous run ended), a job starts at once, otherwise the node waits for the next time slot
     - starts anew
   * - :code:`--requeue` (*Re-queue* in ecFlowUI issues :code:`--requeue=force`)
     - the series restarts: the node waits for the next time slot after the current time; without
       :code:`=force`, nothing is done while a task below is submitted or active
     - starts anew
   * - :code:`--free-dep time` or :code:`--free-dep all`
     - the time dependency is freed, so that a job can start, and its next time slot advances by one slot
     - unchanged

A node held by a parent :code:`day` or :code:`date` does not take part in the change of day: in particular, a
task run by hand while its family waits for another day keeps the comparison with the time of day of its last
requeue or command of the user (e.g. the time of the :code:`--run`), as in the last row of the first table.

The commands act on the node they are given and, for :code:`--run`, :code:`--requeue` and a recursive
:code:`--force`, on every node below it; they leave the series of the nodes above unchanged. When the series is
defined on a family, run, force or requeue the family itself. A recursive :code:`--force` sets the state of the
nodes below without requeueing them: after a recursive :code:`--force complete`, the tasks below stay complete
until the family is requeued.

For example, consider a task whose job aborts on Friday at 12:00, and stays aborted overnight:

.. code-block:: shell

    task t
        time 10:00 20:00 01:00   # every hour from 10am to 8pm

On Saturday at 09:00, after the cause of the failure is repaired:

- :code:`--run` runs a job at once, in place of the 10:00 slot; the series then runs from 11:00 to 20:00;
- :code:`--force complete` runs no job, and consumes the 10:00 slot; the series runs from 11:00 to 20:00;
- :code:`--force queued` runs a job at once, since the time dependency matched on Friday at 12:00 is still free;
  the series then runs from 10:00 to 20:00;
- :code:`--requeue` makes the task wait for its time slots; it runs from 10:00 to 20:00;
- leaving the task aborted runs nothing on Saturday.

If the series is defined on a family above the task, the same applies to commands on the family, with a
recursive :code:`--force` (a non-recursive :code:`--force queued` of the family leaves the aborted task aborted);
a command on the task alone leaves the series of the family holding the run that started on Friday, and the
family stays complete on Saturday once the task completes.
