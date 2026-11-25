#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

"""
Tests of check_definition_keywords.py, on small source trees written in a temporary directory.

Usage: test_check_definition_keywords.py (run by the documentation build, before the check itself).
"""

import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import check_definition_keywords as checker  # noqa: E402

PARSER = 'class {name}Parser {{\n    const char* keyword() const override {{ return "{keyword}"; }}\n}};\n'

GRAMMAR = """Text mentioning "meter" outside the grammar.

.. _grammar:

Grammar
{underline}

.. code-block:: text

    {productions}
{extra}
After the grammar.
"""

# The underline of the heading, built rather than written out: a line of seven "=" reads as a conflict marker to git
UNDERLINE = "=" * len("Grammar")

GLOSSARY = """.. glossary::

{terms}
"""


def term(name: str) -> str:
    return f"   {name}\n      The definition of {name}.\n"


class TestCheck(unittest.TestCase):
    def tree(self, parsers: str, productions: str, terms: str, extra: str = "") -> pathlib.Path:
        root = pathlib.Path(self.directory.name)
        (root / checker.PARSERS).mkdir(parents=True, exist_ok=True)
        (root / checker.PARSERS / "Parsers.hpp").write_text(parsers)
        (root / checker.GRAMMAR).parent.mkdir(parents=True, exist_ok=True)
        (root / checker.GRAMMAR).write_text(GRAMMAR.format(productions=productions, extra=extra, underline=UNDERLINE))
        (root / checker.GLOSSARY).write_text(GLOSSARY.format(terms=terms))
        return root

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.directory.cleanup()

    def test_documented_keywords_pass(self):
        root = self.tree(PARSER.format(name="Label", keyword="label"), 'label : "label"', term("label"))
        self.assertEqual(checker.check(root), [])

    def test_a_missing_production_is_reported(self):
        root = self.tree(PARSER.format(name="Label", keyword="label"), 'other : "other"', term("label"))
        self.assertEqual(len(checker.check(root)), 1)
        self.assertIn("label: no production", checker.check(root)[0])

    def test_a_keyword_quoted_outside_the_grammar_block_is_not_a_production(self):
        root = self.tree(PARSER.format(name="Meter", keyword="meter"), 'other : "other"', term("meter"))
        self.assertIn("meter: no production", checker.check(root)[0])

    def test_a_keyword_inside_another_production_or_a_comment_is_not_a_production(self):
        productions = 'other : "a" >> "label"\n    node : "node" -- see "label"'
        root = self.tree(PARSER.format(name="Label", keyword="label"), productions, term("label"))
        self.assertIn("label: no production", checker.check(root)[0])

    def test_another_production_opening_with_the_keyword_does_not_count(self):
        root = self.tree(PARSER.format(name="Label", keyword="label"), 'other : "label" >> x', term("label"))
        self.assertIn("label: no production", checker.check(root)[0])

    def test_a_production_named_otherwise_and_continuation_lines_count(self):
        productions = 'clock_block : !( "clock" >> x\n          :     >> !( "endclock" >> y )'
        parsers = PARSER.format(name="Clock", keyword="clock") + PARSER.format(name="EndClock", keyword="endclock")
        root = self.tree(parsers, productions, term("clock"))
        self.assertEqual(checker.check(root), [])

    def test_a_missing_term_is_reported(self):
        root = self.tree(PARSER.format(name="Label", keyword="label"), 'label : "label"', term("other"))
        self.assertIn("label: no term", checker.check(root)[0])

    def test_an_indented_line_that_is_not_a_term_does_not_count(self):
        root = self.tree(PARSER.format(name="Label", keyword="label"), 'label : "label"', "   label\n\n   other\n")
        self.assertIn("label: no term", checker.check(root)[0])

    def test_a_keyword_defined_over_several_lines_is_found(self):
        parser = 'const char* keyword() const override {\n        return "label";\n    }\n'
        root = self.tree(parser, 'other : "other"', term("label"))
        self.assertIn("label: no production", checker.check(root)[0])

    def test_a_keyword_from_a_named_constant_is_found(self):
        parser = (
            'static constexpr const char* keyword_label = "label";\n'
            "const char* keyword() const override { return keyword_label; }\n"
        )
        root = self.tree(parser, 'other : "other"', term("label"))
        self.assertIn("label: no production", checker.check(root)[0])

    def test_an_unreadable_keyword_fails(self):
        parser = "const char* keyword() const override { return compute(); }\n"
        root = self.tree(parser, 'label : "label"', term("label"))
        with self.assertRaises(checker.CheckError):
            checker.check(root)

    def test_a_keyword_not_defined_inline_fails(self):
        parser = "const char* keyword() const override;\n"
        root = self.tree(parser, 'label : "label"', term("label"))
        with self.assertRaises(checker.CheckError):
            checker.check(root)

    def test_no_parser_fails(self):
        root = self.tree("", 'label : "label"', term("label"))
        with self.assertRaises(checker.CheckError):
            checker.check(root)

    def test_internal_keywords_and_mapped_terms(self):
        parsers = PARSER.format(name="Defs", keyword="DEFS") + PARSER.format(name="Variable", keyword="edit")
        root = self.tree(parsers, 'variable : "edit"', term("variable"))
        self.assertEqual(checker.check(root), [])



class TestCheckPersona(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.directory.name)
        command = self.root / checker.PERSONA_COMMAND
        command.parent.mkdir(parents=True)
        command.write_text("constexpr std::array<long, 3> minimum_version{5, 20, 0};\n")

    def tearDown(self):
        self.directory.cleanup()

    def page(self, name: str, text: str):
        path = self.root / checker.PERSONA_PAGES[name]
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def complete(self):
        for name in checker.PERSONA_PAGES:
            self.page(name, checker.LINUX_NOTE + "\n")
        self.page("the attribute", checker.LINUX_NOTE + "\nClients of version 5.20.0 or later.\n")

    def test_complete_references_pass(self):
        self.complete()
        self.assertEqual(checker.check_persona(self.root), [])

    def test_the_note_wrapped_and_indented_counts(self):
        self.complete()
        wrapped = checker.LINUX_NOTE.replace(": ", ":\n      ").replace(" Personas ", "\n   Personas ")
        self.assertNotIn(checker.LINUX_NOTE, wrapped)
        self.page("the --persona command", "::\n\n   " + wrapped + "\n")
        self.assertEqual(checker.check_persona(self.root), [])

    def test_a_missing_page_is_reported(self):
        self.complete()
        (self.root / checker.PERSONA_PAGES["the --persona command"]).unlink()
        gaps = checker.check_persona(self.root)
        self.assertEqual(len(gaps), 1)
        self.assertIn("missing, the reference of the --persona command", gaps[0])

    def test_a_missing_note_is_reported_for_each_page(self):
        self.complete()
        for name in checker.PERSONA_PAGES:
            self.page(name, "Clients of version 5.20.0 or later.\n")
        gaps = checker.check_persona(self.root)
        self.assertEqual(len(gaps), len(checker.PERSONA_PAGES))
        self.assertTrue(all("no note on Linux" in gap for gap in gaps))

    def test_the_minimum_version_is_that_of_the_client(self):
        self.complete()
        (self.root / checker.PERSONA_COMMAND).write_text("constexpr std::array<long, 3> minimum_version{5, 21, 3};\n")
        gaps = checker.check_persona(self.root)
        self.assertEqual(len(gaps), 1)
        self.assertIn("5.21.3 or later", gaps[0])

    def test_another_version_ending_alike_does_not_count(self):
        self.complete()
        for other in ("15.20.0", "5.20.01", "v5.20.0x"):
            self.page("the attribute", checker.LINUX_NOTE + f"\nClients of version {other} or later.\n")
            gaps = checker.check_persona(self.root)
            self.assertEqual(len(gaps), 1, other)
            self.assertIn("5.20.0 or later", gaps[0])

    def test_an_unreadable_minimum_version_fails(self):
        self.complete()
        (self.root / checker.PERSONA_COMMAND).write_text("// no version\n")
        with self.assertRaises(checker.CheckError):
            checker.check_persona(self.root)



class TestMain(unittest.TestCase):
    """The entry point, as the documentation build runs it: its exit status, its diagnostics and its stamp file."""

    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.directory.name) / "source"
        self.stamp = pathlib.Path(self.directory.name) / "check.stamp"

    def tearDown(self):
        self.directory.cleanup()

    def write(self, relative: str, text: str):
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def documented(self, note: bool = True):
        self.write(checker.PARSERS + "/Parsers.hpp", PARSER.format(name="Label", keyword="label"))
        self.write(checker.GRAMMAR, GRAMMAR.format(productions='label : "label"', extra="", underline=UNDERLINE))
        self.write(checker.GLOSSARY, GLOSSARY.format(terms=term("label")))
        self.write(checker.PERSONA_COMMAND, "constexpr std::array<long, 3> minimum_version{5, 20, 0};\n")
        for name, page in checker.PERSONA_PAGES.items():
            self.write(page, (checker.LINUX_NOTE if note else "") + "\nClients of version 5.20.0 or later.\n")

    def run_main(self, *arguments):
        saved = sys.argv
        sys.argv = ["check_definition_keywords.py", *arguments]
        errors = io.StringIO()
        try:
            with contextlib.redirect_stderr(errors):
                status = checker.main()
        finally:
            sys.argv = saved
        return status, errors.getvalue()

    def test_success_writes_the_stamp(self):
        self.documented()
        status, errors = self.run_main(str(self.root), str(self.stamp))
        self.assertEqual((status, errors), (0, ""))
        self.assertTrue(self.stamp.exists())

    def test_gaps_fail_without_a_stamp(self):
        self.documented(note=False)
        status, errors = self.run_main(str(self.root), str(self.stamp))
        self.assertEqual(status, 1)
        self.assertEqual(errors.count("no note on Linux"), len(checker.PERSONA_PAGES))
        self.assertFalse(self.stamp.exists())

    def test_an_unreadable_source_fails_without_a_stamp(self):
        self.documented()
        (self.root / checker.PERSONA_COMMAND).write_text("// no version\n")
        status, errors = self.run_main(str(self.root), str(self.stamp))
        self.assertEqual(status, 1)
        self.assertIn("minimum_version", errors)
        self.assertFalse(self.stamp.exists())


if __name__ == "__main__":
    unittest.main()
