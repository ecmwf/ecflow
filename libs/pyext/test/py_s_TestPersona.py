# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# The persona command of the Python client, against a test server. The server does not enable Personas: it records
# them all the same, and runs every command as its own account; running commands as a Persona is tested by the
# privileged suite (s_persona).

import pytest

import ecflow_test_util as Test
from ecflow import Defs, Family, Persona, Suite, Task


@pytest.fixture(scope="module")
def ci():
    with Test.Server() as ctx:
        client, _ = ctx
        yield client


def read(ci, path):
    """The reply of 'read', as a dictionary of its lines key=value"""
    return dict(line.split("=", 1) for line in ci.persona("read", path).splitlines())


def test_the_four_operations(ci):
    defs = Defs()
    defs.add_suite(Suite("p", Persona("alice"), Family("f", Task("t"))))
    ci.load(defs)

    assert read(ci, "/p/f/t") == {"persona": "<n/a>", "effective": "alice", "origin": "/p"}

    assert ci.persona("create", "/p/f", "charlie") == ""
    assert read(ci, "/p/f/t") == {"persona": "<n/a>", "effective": "charlie", "origin": "/p/f"}
    assert read(ci, "/p/f") == {"persona": "charlie", "effective": "charlie", "origin": "/p/f"}

    assert ci.persona("update", "/p/f", "bob") == ""
    assert read(ci, "/p/f/t") == {"persona": "<n/a>", "effective": "bob", "origin": "/p/f"}

    assert ci.persona("remove", "/p/f") == ""
    assert read(ci, "/p/f/t") == {"persona": "<n/a>", "effective": "alice", "origin": "/p"}

    # The changes reach the definitions of the client
    ci.persona("create", "/p/f/t", "bob")
    ci.sync_local()
    assert ci.get_defs().find_abs_node("/p/f/t").get_persona() == Persona("bob")
    assert ci.get_defs().find_abs_node("/p/f").get_persona() is None

    ci.persona("remove", "/p")
    ci.persona("remove", "/p/f/t")
    assert read(ci, "/p/f/t") == {"persona": "<n/a>", "effective": "<n/a>", "origin": "<n/a>"}
    ci.delete("/p")


def test_refusals(ci):
    defs = Defs()
    defs.add_suite(Suite("r", Persona("alice"), Task("t")))
    ci.load(defs)

    with pytest.raises(RuntimeError, match="already has a Persona"):
        ci.persona("create", "/r", "bob")
    with pytest.raises(RuntimeError, match="has no Persona"):
        ci.persona("update", "/r/t", "bob")
    with pytest.raises(RuntimeError, match="has no Persona"):
        ci.persona("remove", "/r/t")
    with pytest.raises(RuntimeError, match="Invalid Persona"):
        ci.persona("create", "/r/t", "not a user")
    with pytest.raises(RuntimeError, match="expected an operation"):
        ci.persona("frobnicate", "/r/t", "bob")
    with pytest.raises(RuntimeError):
        ci.persona("read", "/no/such/node")
    with pytest.raises(RuntimeError, match="requires a user"):
        ci.persona("create", "/r/t")
    with pytest.raises(RuntimeError, match="requires a user"):
        ci.persona("update", "/r")
    with pytest.raises(RuntimeError, match="does not take a user"):
        ci.persona("read", "/r", "bob")
    with pytest.raises(RuntimeError, match="does not take a user"):
        ci.persona("remove", "/r", "bob")

    # Nothing changed
    assert read(ci, "/r") == {"persona": "alice", "effective": "alice", "origin": "/r"}
    assert read(ci, "/r/t") == {"persona": "<n/a>", "effective": "alice", "origin": "/r"}
    ci.delete("/r")
