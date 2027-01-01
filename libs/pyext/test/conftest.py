# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

"""
Shared pytest configuration for the ecFlow Python binding tests.

This file is intentionally minimal.  Most unit tests only need a working
``import ecflow`` and use bare ``assert`` statements.  Global fixtures or
hooks should only be added here when they are genuinely shared by several
files.
"""

import pytest # to ensure pytest is available

def pytest_configure(config):
    """Ensure ecflow is importable before any test is collected."""
    try:
        import ecflow  # noqa: F401
    except ImportError as exc:
        raise RuntimeError(
            "Could not import ecflow. Make sure the binding is on PYTHONPATH."
        ) from exc


@pytest.fixture
def own_tmpdir(tmp_path, monkeypatch):
    """Sets TMPDIR to a directory used by the current test only.

    JobCreationCtrl.generate_temp_dir() always uses the same name inside TMPDIR, and deletes what it finds there. Tests
    of different files run in parallel under CTest, so without this fixture one could delete the files of another.
    """
    monkeypatch.setenv("TMPDIR", str(tmp_path))
