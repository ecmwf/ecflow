# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# The extraction of the Rust API reference (extract_api.py): what each kind of declaration yields, so that a change of
# the extractor that drops or alters an item fails here, rather than only showing as a change of the generated reference.

import importlib.util
import pathlib

import pytest

HERE = pathlib.Path(__file__).resolve().parent


@pytest.fixture(scope="module")
def extract():
    spec = importlib.util.spec_from_file_location("extract_api", HERE / "extract_api.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


SOURCE = """\
/// A plain type.
pub struct Plain {
    /// A public field.
    pub value: u8,
    hidden: u8,
}

impl Plain {
    // ==================== Making ====================

    /// A public function.
    pub const fn new(value: u8) -> Self {
        Self { value, hidden: 0 }
    }

    fn private(&self) -> u8 {
        self.hidden
    }
}

/// A request borrowing its argument.
#[derive(Debug)]
pub enum Request<'a> {
    /// With an argument.
    Create(&'a str),
    /// Without.
    Read,
    /// With an argument.
    Update(&'a str),
    /// Without.
    Remove,
}

impl Request<'_> {
    const fn operation(&self) -> &'static str {
        "create"
    }
}

impl<'a> Request<'a> {
    /// A public method of a generic impl.
    pub fn argument(&self) -> &'a str {
        ""
    }
}

struct Private {
    pub value: u8,
}

/// A free function.
pub fn version() -> String {
    String::new()
}
"""


def members(items, name):
    return [(member[1], member[2]) for member in items[name][2]]


def test_items_of_each_kind(extract, tmp_path):
    path = tmp_path / "source.rs"
    path.write_text(SOURCE)
    items = extract.parse(path, None)

    assert list(items) == ["Plain", "Request", "version"]  # the private type left out
    assert items["Plain"][0] == "pub struct Plain"
    assert members(items, "Plain") == [("value", "value: u8"), ("new", "pub const fn new(value: u8) -> Self")]
    assert items["Plain"][2][1][0] == "Making"  # the group of the method

    # A type with a lifetime, its tuple variants, and the public methods of a generic impl only
    assert items["Request"][0] == "pub enum Request<'a>"
    assert members(items, "Request") == [
        ("Create", "Create(&'a str)"),
        ("Read", "Read"),
        ("Update", "Update(&'a str)"),
        ("Remove", "Remove"),
        ("argument", "pub fn argument(&self) -> &'a str"),
    ]
    assert items["Request"][2][0][3] == ["With an argument."]

    assert items["version"][0] == "pub fn version() -> String"


def test_persona_items_of_the_crate(extract):
    client = HERE.parents[1] / "rust" / "crates" / "ecflow" / "src" / "client.rs"
    items = extract.parse(client, None)

    assert items["PersonaRequest"][0] == "pub enum PersonaRequest<'a>"
    assert [member[2] for member in items["PersonaRequest"][2]] == ["Create(&'a str)", "Read", "Update(&'a str)", "Remove"]
    assert items["NodePersona"][0] == "pub struct NodePersona"
    assert [member[2] for member in items["NodePersona"][2]] == [
        "persona: Option<String>",
        "effective: Option<String>",
        "origin: Option<String>",
    ]
    persona = [member for member in items["Client"][2] if member[1] == "persona"]
    assert len(persona) == 1
    assert persona[0][2] == "pub fn persona(&mut self, path: &str, request: PersonaRequest<'_>) -> Result<Option<NodePersona>>"
