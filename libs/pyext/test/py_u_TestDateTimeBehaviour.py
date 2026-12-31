# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

"""The texts and the errors related to dates and times that a Python script can observe.

The time of a suite is set by loading its calendar from the text of a checkpoint.
"""

import ecflow
import pytest

CHECKPOINT = """#5.0.0
defs_state MIGRATE state>:queued cal_count:0
suite s # begun:1 state:queued
  calendar initTime:{time} suiteTime:{time} duration:00:00:00 initLocalTime:{time} lastTime:{time}
  task t # state:complete {state}
endsuite
# enddef
"""


def load_task(directory, time, state):
    """Return the definitions loaded from a checkpoint, and the task /s/t."""
    path = directory / "checkpoint.def"
    path.write_text(CHECKPOINT.format(time=time, state=state))
    defs = ecflow.Defs(str(path))
    return defs, defs.find_abs_node("/s/t")


@pytest.mark.parametrize(
    "time, state, simple, iso, iso_extended",
    [
        (
            "2012-Jul-16 16:19:35",
            "",
            "2012-Jul-16 16:19:35",
            "20120716T161935",
            "2012-07-16T16:19:35",
        ),
        (
            "2012-Jul-06 01:02:03",
            "dur:00:00:01",
            "2012-Jul-06 01:02:04",
            "20120706T010204",
            "2012-07-06T01:02:04",
        ),
        # Across the end of a year, and across the leap day
        (
            "2012-Dec-31 23:59:59",
            "dur:00:00:01",
            "2013-Jan-01 00:00:00",
            "20130101T000000",
            "2013-01-01T00:00:00",
        ),
        (
            "2012-Feb-28 00:00:00",
            "dur:48:00:00",
            "2012-Mar-01 00:00:00",
            "20120301T000000",
            "2012-03-01T00:00:00",
        ),
        # More than one year
        (
            "2009-Oct-12 00:00:00",
            "dur:9743:35:07",
            "2010-Nov-21 23:35:07",
            "20101121T233507",
            "2010-11-21T23:35:07",
        ),
        # A fraction of a second
        (
            "2012-Jul-16 16:19:35",
            "dur:00:00:01.500000",
            "2012-Jul-16 16:19:36.500000",
            "20120716T161936.500000",
            "2012-07-16T16:19:36.500000",
        ),
    ],
)
def test_state_change_time(tmp_path, time, state, simple, iso, iso_extended):
    """The time of the last state change is the start of the suite plus the duration."""
    defs, task = load_task(tmp_path, time, state)
    assert task.get_state_change_time() == iso_extended
    assert task.get_state_change_time("iso_extended") == iso_extended
    assert task.get_state_change_time("iso") == iso
    assert task.get_state_change_time("simple") == simple
    assert task.get_state_change_time("unknown") == simple


def test_state_change_time_counts_from_the_real_start(tmp_path):
    """The start is the one of the clock of the machine, not the time of the suite."""
    path = tmp_path / "checkpoint.def"
    path.write_text(
        "#5.0.0\n"
        "defs_state MIGRATE state>:queued cal_count:0\n"
        "suite s # begun:1 state:queued\n"
        "  calendar initTime:2009-Oct-12 00:00:00 suiteTime:2010-Nov-21 23:35:07 duration:9743:35:07"
        " initLocalTime:2026-Jul-09 09:11:11 lastTime:2027-Aug-19 08:46:18\n"
        "  task t # state:complete dur:01:00:00\n"
        "endsuite\n"
        "# enddef\n"
    )
    defs = ecflow.Defs(str(path))  # kept, because the task does not keep its definitions alive
    task = defs.find_abs_node("/s/t")
    assert task.get_state_change_time("simple") == "2026-Jul-09 10:11:11"


def test_state_change_time_of_a_suite_that_has_not_begun():
    """Without a calendar, every format gives the same text."""
    defs = ecflow.Defs()
    task = defs.add_suite("s").add_task("t")
    for text_format in ("iso_extended", "iso", "simple"):
        assert task.get_state_change_time(text_format) == "not-a-date-time"


@pytest.mark.parametrize(
    "day, month, year",
    [(29, 2, 2011), (30, 2, 2012), (31, 4, 2012), (29, 2, 1900), (1, 1, 1399), (1, 1, 10000)],
)
def test_impossible_date_is_an_index_error(day, month, year):
    """A date that does not exist raises IndexError, and not another exception."""
    with pytest.raises(IndexError):
        ecflow.Date(day, month, year)
    with pytest.raises(IndexError):
        ecflow.Clock(day, month, year)


@pytest.mark.parametrize(
    "day, month, year", [(29, 2, 2012), (29, 2, 2000), (1, 1, 1400), (31, 12, 9999)]
)
def test_unusual_date_is_accepted(day, month, year):
    """Leap days and the limits of the range are valid."""
    assert str(ecflow.Date(day, month, year)) == f"date {day}.{month}.{year}"
    assert str(ecflow.Clock(day, month, year)) == f"clock real {day}.{month}.{year} "


@pytest.mark.parametrize("ymd", ["20110229", "20120230", "20121301", "13991231"])
def test_impossible_repeat_date_is_rejected(ymd):
    """The dates of a repeat are validated."""
    with pytest.raises(RuntimeError):
        ecflow.RepeatDateList("YMD", [int(ymd)])
