# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

import copy

import pytest

import ecflow
from ecflow import Defs, Family, Persona, Suite, Task


def test_persona_construction():
    persona = Persona("alice")
    assert persona.user() == "alice"
    assert str(persona) == "alice"
    assert repr(persona) == "Persona('alice')"
    assert Persona("_svc.ops-1").user() == "_svc.ops-1"


@pytest.mark.parametrize("value", ["", "al ice", "-alice", "alice:ops", "alice/x", "älice", "1234", "a" * 33])
def test_persona_refuses_names_that_are_not_portable(value):
    with pytest.raises(RuntimeError):
        Persona(value)


def test_persona_equality_copy_and_hash():
    assert Persona("alice") == Persona("alice")
    assert not (Persona("alice") == Persona("bob"))
    original = Persona("alice")
    duplicate = copy.copy(original)
    assert duplicate == original
    assert len({Persona("alice"), Persona("alice"), Persona("bob")}) == 2


@pytest.mark.parametrize("other", [None, "alice", 1, object()])
def test_persona_compared_with_other_types(other):
    # Unequal, in both orders, without raising: Python falls back on identity
    assert not (Persona("alice") == other)
    assert not (other == Persona("alice"))
    assert Persona("alice") != other
    assert Persona("alice") in [other, Persona("alice")]
    assert Persona("bob") not in [other, Persona("alice")]


@pytest.mark.parametrize("make", [lambda: Suite("n"), lambda: Family("n"), lambda: Task("n")])
def test_persona_on_each_kind_of_node(make):
    node = make()
    assert node.get_persona() is None
    assert node.add_persona(Persona("alice")) is node  # chaining
    assert node.get_persona() == Persona("alice")

    # At most one Persona per node
    with pytest.raises(RuntimeError):
        node.add_persona(Persona("bob"))

    # The Persona returned is a copy, still valid once the Persona of the node is deleted
    held = node.get_persona()
    node.delete_persona()
    assert held == Persona("alice")
    assert node.get_persona() is None
    with pytest.raises(RuntimeError):
        node.delete_persona()

    # Added from text, validated as a Persona
    assert node.add_persona("bob") is node
    assert node.get_persona() == Persona("bob")
    node.delete_persona()
    with pytest.raises(RuntimeError):
        node.add_persona("not a user")
    assert node.get_persona() is None


def test_persona_in_constructors():
    defs = Defs()
    defs.add_suite(Suite("s", Persona("alice"), Family("f", Persona("charlie"), Task("t", Persona("bob")))))
    assert defs.find_abs_node("/s").get_persona() == Persona("alice")
    assert defs.find_abs_node("/s/f").get_persona() == Persona("charlie")
    assert defs.find_abs_node("/s/f/t").get_persona() == Persona("bob")


def test_effective_persona_and_its_origin():
    defs = Defs()
    suite = defs.add_suite("s")
    family = suite.add_family("f")
    task = family.add_task("t")
    assert task.get_effective_persona() is None  # no Persona on the path: the server account
    assert task.get_effective_persona_origin() is None

    suite.add_persona("alice")
    assert task.get_effective_persona() == Persona("alice")
    assert task.get_effective_persona_origin() == "/s"
    family.add_persona("charlie")
    assert task.get_effective_persona() == Persona("charlie")
    assert task.get_effective_persona_origin() == "/s/f"
    task.add_persona("bob")
    assert task.get_effective_persona() == Persona("bob")
    assert task.get_effective_persona_origin() == "/s/f/t"
    assert suite.get_effective_persona() == Persona("alice")
    assert suite.get_effective_persona_origin() == "/s"

    # Removing the closest one falls back to the next one towards the suite
    task.delete_persona()
    family.delete_persona()
    assert task.get_effective_persona() == Persona("alice")
    assert task.get_effective_persona_origin() == "/s"


def test_persona_in_definitions(tmp_path):
    defs = Defs()
    defs.add_suite(Suite("s", Persona("alice"), Family("f", Persona("charlie"), Task("t"))))
    text = str(defs)
    assert "persona alice\n" in text
    assert "persona charlie\n" in text

    # Written and read back identically
    path = tmp_path / "personas.def"
    defs.save_as_defs(str(path))
    reread = Defs(str(path))
    assert reread == defs
    assert reread.find_abs_node("/s/f").get_persona() == Persona("charlie")

    # Equality takes the Persona into account
    other = Defs()
    other.add_suite(Suite("s", Persona("bob"), Family("f", Persona("charlie"), Task("t"))))
    assert not (other == defs)

    # Copies keep the Personas
    assert copy.copy(defs.find_abs_node("/s")).get_persona() == Persona("alice")


def test_persona_of_an_alias(tmp_path):
    # An alias holds no Persona: it uses the Persona of its task
    path = tmp_path / "alias.def"
    path.write_text(
        "defs_state MIGRATE\n"
        "suite s\n"
        "  persona alice\n"
        "  task t\n"
        "    persona bob\n"
        "    alias a\n"
        "    endalias\n"
        "endsuite\n"
    )
    defs = Defs(str(path))
    task = defs.find_abs_node("/s/t")
    aliases = list(task)
    assert len(aliases) == 1 and isinstance(aliases[0], ecflow.Alias)
    alias = aliases[0]

    assert alias.get_persona() is None
    with pytest.raises(RuntimeError, match="alias"):
        alias.add_persona(Persona("carol"))
    with pytest.raises(RuntimeError, match="alias"):
        alias.add_persona("carol")
    assert alias.get_persona() is None

    assert alias.get_effective_persona() == Persona("bob")
    assert alias.get_effective_persona_origin() == "/s/t"
    task.delete_persona()
    assert alias.get_effective_persona() == Persona("alice")
    assert alias.get_effective_persona_origin() == "/s"
