.. SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
.. SPDX-License-Identifier: Apache-2.0

ecflow.RepeatDateTime
/////////////////////


.. py:class:: RepeatDateTime
   :module: ecflow

   Bases: :py:class:`~pybind11_builtins.pybind11_object`

Allows a :term:`node` to be repeated based on date+time instants (using yyyymmddTHHMMSS format).

A node can only have one :term:`repeat`.
The repeat name can be referenced in :term:`trigger` expressions.
The trigger expression referencing a RepeatDate will use date arithmetic
Here (/suite/family:YMD + 1) uses date arithmetic only, the result is still an integer

   trigger /suite/family:YMD + 1 > 20190101

Constructor::

   RepeatDateTime(name, start, end[, delta])
      string name:         The name of the repeat. The Repeat can be referenced in
                           trigger expressions using this name
      string start:        Start date+time instant, formatted as yyyymmddTHHMMSS
      string end:          End date+time instant, formatted as yyyymmddTHHMMSS
      string delta:        The increment duration used to update the instant when iterating,
                           formatted as [+|-]H[:MM[:SS]], with minutes and seconds below 60;
                           a leading sign applies to the whole duration (e.g. '-00:30:00').
                           If not provided, the default delta is '24:00:00'.

Exception:

- Throws a RuntimeError if start/end are not valid date+time instants
- Throws a RuntimeError if start/end, or the instant one step after the end, are not in the range from
  16770921T001244 to 22620411T234716
- Throws a RuntimeError if delta is not a valid duration, or is longer than 2562047:47:16

Usage:

.. code-block:: python

   rep = RepeatDateTime('DATETIME', '20050130T000000', '20050203T000000')
   rep = RepeatDateTime('DATETIME', '20050130T000000', '20050203T000000', '48:00:00')
   t = Task('t1',
            RepeatDateTime('DATETIME', '20050130T000000', '20050203T120000', '1:00:00'))

Accessor methods::

   current_index() -> int
      Zero-based position: (seconds(current) - seconds(start)) / seconds(step).
   current_value() -> str
      The current instant as a string in yyyymmddTHHMMSS format.


.. py:method:: RepeatDateTime.change(self: ecflow.RepeatDateTime, value: str) -> None
   :module: ecflow

Change the Repeat as --alter change repeat does: a plain value changes the current value; options (--begin, --end, --step, --current) change the given attributes together.


.. py:method:: RepeatDateTime.current_index(self: ecflow.RepeatDateTime) -> int
   :module: ecflow

Return the zero-based index of the current instant position:
(seconds(current) - seconds(start)) / seconds(step).


.. py:method:: RepeatDateTime.current_value(self: ecflow.RepeatDateTime) -> object
   :module: ecflow

Return the current instant as a string in yyyymmddTHHMMSS format.


.. py:method:: RepeatDateTime.end(self: ecflow.RepeatDateTime) -> int
   :module: ecflow

Return the end date as an integer (i.e. seconds since 19700101T000000)


.. py:method:: RepeatDateTime.name(self: ecflow.RepeatDateTime) -> str
   :module: ecflow

Return the name of the repeat.


.. py:method:: RepeatDateTime.start(self: ecflow.RepeatDateTime) -> int
   :module: ecflow

Return the start date as an integer (i.e. seconds since 19700101T000000)


.. py:method:: RepeatDateTime.step(self: ecflow.RepeatDateTime) -> int
   :module: ecflow

Return the step increment (in seconds). This is used to update the repeat, until end instant is reached
