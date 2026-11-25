#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

"""
Checks that every keyword of the definition file parser is documented, and that the references of the Persona state
the minimum client version and the restriction to Linux.

Each keyword registered by a parser of the definition file (libs/node/src/ecflow/node/parser) must have:

- a production in the grammar block of docs/ug/user_manual/definition_file_format.rst, named after the keyword
  (or as listed in PRODUCTION), whose definition (its line and continuation lines, comments after "--" removed)
  holds the quoted keyword;
- a term in the glossary of docs/glossary.rst.

The references of the Persona (its attribute, the --persona command, generated from docs/client_api/help.json, and the
setting enabling Personas) must each hold the note on Linux (LINUX_NOTE); the reference of the attribute must also state
the minimum client version, read from the client (libs/base/src/ecflow/base/cts/user/PersonaCmd.cpp).

Usage: check_definition_keywords.py <source directory> [<stamp file>]

- Exits with status 1, listing the gaps, when any is found, or when the keywords cannot be read.
- Writes the stamp file, when given, once the check passes.
"""

import pathlib
import re
import sys

# Keywords that only appear in the files written by the server (checkpoint and state), never in a definition file
# written by users
INTERNAL = {"DEFS", "defs_state", "history", "calendar", "alias"}

# Keywords defined by a production named otherwise
PRODUCTION = {"edit": "variable", "clock": "clock_block", "endclock": "clock_block"}

# Keywords documented under the glossary term of another keyword
GLOSSARY_TERM = {"edit": "variable", "endclock": "clock"}

PARSERS = "libs/node/src/ecflow/node/parser"
GRAMMAR = "docs/ug/user_manual/definition_file_format.rst"
GLOSSARY = "docs/glossary.rst"

# The references of the Persona that state the restriction to Linux, and the one that states the minimum client version
PERSONA_PAGES = {
    "the attribute": "docs/ug/user_manual/text_based_suite_definition/attributes/persona.rst",
    "the --persona command": "docs/client_api/api/persona.rst",
    "the setting enabling Personas": "docs/ug/user_manual/ecflow_server/start_up_files_for_ecflow_server/server_configuration.rst",
}
PERSONA_VERSION_PAGE = "the attribute"
PERSONA_COMMAND = "libs/base/src/ecflow/base/cts/user/PersonaCmd.cpp"
LINUX_NOTE = (
    "Commands run as a Persona on Linux only: on any other platform, a server enabling Personas refuses to start, "
    "and a Persona has no effect on the account that runs commands."
)
MINIMUM_VERSION = re.compile(r"minimum_version\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}")

KEYWORD_DECLARATION = re.compile(r"keyword\(\)\s*const\s*override")
KEYWORD_DEFINITION = re.compile(r"keyword\(\)\s*const\s*override\s*\{\s*return\s+([^;]+?)\s*;\s*\}", re.S)
CONSTANT = re.compile(r'constexpr\s+const\s+char\s*\*\s*(\w+)\s*=\s*"([^"]+)"')


class CheckError(Exception):
    """The documentation, or the parsers, cannot be read as expected."""


def parser_keywords(source: pathlib.Path) -> set:
    """Returns the keywords returned by the parsers, as literals or named constants."""
    keywords = set()
    files = sorted((source / PARSERS).glob("*.hpp")) + sorted((source / PARSERS).glob("*.cpp"))
    for path in files:
        text = path.read_text()
        constants = dict(CONSTANT.findall(text))
        values = KEYWORD_DEFINITION.findall(text)
        if len(values) != len(KEYWORD_DECLARATION.findall(text)):
            raise CheckError(f"{path}: a keyword() is not defined inline as 'return <value>;'")
        for value in values:
            if value.startswith('"') and value.endswith('"'):
                keywords.add(value[1:-1])
            elif value in constants:
                keywords.add(constants[value])
            else:
                raise CheckError(f"{path}: cannot resolve the keyword {value}")
    if not keywords:
        raise CheckError(f"no keyword found in {source / PARSERS}")
    return keywords


def grammar_block(text: str) -> str:
    """Returns the code block of the grammar, after the 'grammar' label."""
    start = text.find(".. _grammar:")
    block = text.find(".. code-block:: text", start) if start >= 0 else -1
    if block < 0:
        raise CheckError(f"{GRAMMAR}: no grammar code block after '.. _grammar:'")
    lines = []
    for line in text[block:].splitlines()[1:]:
        if line and not line.startswith(" "):
            break
        lines.append(line)
    return "\n".join(lines)


def productions(grammar: str) -> dict:
    """Returns the definition of each production: its line and continuation lines, comments removed."""
    found = {}
    name = None
    for line in grammar.splitlines():
        line = line.split("--")[0]
        start = re.match(r"^\s*(\w+)\s*:(.*)$", line)
        if start:
            name = start.group(1)
            found[name] = found.get(name, "") + " " + start.group(2)
        elif name and re.match(r"^\s*:", line):
            found[name] += " " + line.split(":", 1)[1]
        elif line.strip():
            name = None
    return found


def has_production(grammar: str, keyword: str) -> bool:
    """Returns whether the production of the keyword exists and holds the quoted keyword."""
    return f'"{keyword}"' in productions(grammar).get(PRODUCTION.get(keyword, keyword), "")


def glossary_terms(text: str) -> set:
    """Returns the terms of the glossary: lines indented by three spaces, followed by their definition."""
    start = text.find(".. glossary::")
    if start < 0:
        raise CheckError(f"{GLOSSARY}: no glossary directive")
    lines = text[start:].splitlines()
    terms = set()
    for index, line in enumerate(lines):
        if re.match(r"^   \S", line):
            following = next((other for other in lines[index + 1 :] if other.strip()), "")
            if following.startswith("      "):
                terms.add(line.strip())
    return terms


def check(source: pathlib.Path) -> list:
    """Returns the gaps in the documentation of the keywords."""
    grammar = grammar_block((source / GRAMMAR).read_text())
    terms = glossary_terms((source / GLOSSARY).read_text())
    gaps = []
    for keyword in sorted(parser_keywords(source) - INTERNAL):
        if not has_production(grammar, keyword):
            gaps.append(f"{keyword}: no production in the grammar of {GRAMMAR}")
        if GLOSSARY_TERM.get(keyword, keyword) not in terms:
            gaps.append(f"{keyword}: no term in {GLOSSARY}")
    return gaps


def minimum_version(source: pathlib.Path) -> str:
    """Returns the first version supporting Personas, as the client names it to explain an older server."""
    match = MINIMUM_VERSION.search((source / PERSONA_COMMAND).read_text())
    if not match:
        raise CheckError(f"{PERSONA_COMMAND}: no minimum_version{{major, minor, patch}}")
    return ".".join(match.groups())


def words(text: str) -> str:
    """Returns the text with every run of white space as one space, as a sentence wrapped or indented reads."""
    return " ".join(text.split())


def check_persona(source: pathlib.Path) -> list:
    """Returns the gaps in the references of the Persona."""
    version = minimum_version(source)
    gaps = []
    for name, page in PERSONA_PAGES.items():
        path = source / page
        if not path.is_file():
            gaps.append(f"{page}: missing, the reference of {name}")
            continue
        text = words(path.read_text())
        if words(LINUX_NOTE) not in text:
            gaps.append(f"{page}: no note on Linux in the reference of {name}")
        stated = re.compile(r"(?<![\w.])" + re.escape(version) + r"(?![\w.]) or later")
        if name == PERSONA_VERSION_PAGE and not stated.search(text):
            gaps.append(f"{page}: the minimum client version, {version} or later, is not stated")
    return gaps


def main() -> int:
    source = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    try:
        gaps = check(source) + check_persona(source)
    except CheckError as error:
        print(f"check_definition_keywords: {error}", file=sys.stderr)
        return 1
    for gap in gaps:
        print(f"check_definition_keywords: {gap}", file=sys.stderr)
    if gaps:
        return 1
    if len(sys.argv) > 2:
        pathlib.Path(sys.argv[2]).touch()
    return 0


if __name__ == "__main__":
    sys.exit(main())
