// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;
using namespace ecf::test::scaffold;

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_PersonaAttr)

///
/// @brief Verifies that a persona attribute returns the user it was created with and is printed as the persona keyword
///        followed by the user.
///
ECF_TEST_CASE(test_persona_attr_holds_a_user) {
    auto persona = PersonaAttr::create("alice");

    ECF_CHECK_EQUAL(persona.user(), "alice");
    ECF_CHECK_EQUAL(persona.toString(), "persona alice");
}

///
/// @brief Verifies that a persona accepts names of 1 to 32 characters containing letters, digits, dots, underscores and
///        non-leading hyphens, including names beginning with a digit followed by letters.
///
ECF_TEST_CASE(test_persona_attr_valid_names) {
    for (const std::string value :
         {"a",                                /* 1 character */
          "abcdefghijklmnopqrstuvwxyz012345", /* 32 characters */
          "ABCDEFGHIJKLMNOPQRSTUVWXYZ",       /* every upper-case letter */
          "abcdefghijklmnopqrstuvwxyz",       /* every lower-case letter */
          "a0123456789",                      /* every digit, after a letter */
          "first.last",                       /* '.' */
          "_svc",                             /* '_', leading */
          "svc-ecflow",                       /* '-', not leading */
          "1alice",                           /* a leading digit, not digits only */
          "none" /* an ordinary name: the reply of read writes <n/a> for an absent value */}) {
        ECF_CHECKM(PersonaAttr::is_valid(value), {"Expected '", value, "' to be valid"});
        ECF_CHECK_NO_THROW(PersonaAttr::create(value));
        ECF_CHECK_EQUAL(PersonaAttr::create(value).user(), value);
    }
}

///
/// @brief Verifies that a persona refuses a name that is empty, too long, made only of digits, starts with a hyphen or
///        has other characters, and that the error quotes the name.
///
ECF_TEST_CASE(test_persona_attr_invalid_names) {
    for (const std::string value : {"",                                  /* empty */
                                    "abcdefghijklmnopqrstuvwxyz0123456", /* 33 characters */
                                    "-alice",                            /* leading hyphen */
                                    "1000",                              /* digits only */
                                    "0",                                 /* a single digit */
                                    "alice:ops",                         /* a group is not part of a Persona */
                                    "al ice",
                                    " alice",
                                    "alice\t",
                                    "alice/ops",
                                    "alice$",
                                    "ali*ce",
                                    "\xc3\xa9lise" /* a character outside the portable set */}) {
        ECF_CHECKM(!PersonaAttr::is_valid(value), {"Expected '", value, "' to be invalid"});
        try {
            (void)PersonaAttr::create(value);
            ECF_CHECKM(false, {"Expected an exception for '", value, "'"});
        }
        catch (const std::runtime_error& e) {
            const std::string msg = e.what();
            ECF_CHECKM(msg.find("'" + value + "'") != std::string::npos,
                       {"Expected the message to name the value '", value, "', got: ", msg});
        }
    }
}

///
/// @brief Verifies that two personas are equal only when the user names are identical, including the case.
///
ECF_TEST_CASE(test_persona_attr_equality) {
    ECF_CHECK(PersonaAttr::create("alice") == PersonaAttr::create("alice"));
    ECF_CHECK(!(PersonaAttr::create("alice") == PersonaAttr::create("bob")));
    ECF_CHECK(!(PersonaAttr::create("alice") == PersonaAttr::create("Alice")));
}

///
/// @brief Verifies that a persona attribute is unchanged after being saved and restored.
///
ECF_TEST_CASE(test_persona_attr_serialisation) {
    doSaveAndRestore(AutomaticFileLocation{std::string{"persona_attr"}}.path().string(), PersonaAttr::create("alice"));
}

///
/// @brief Verifies that restoring a persona from an archive that holds an invalid user name is refused.
///
ECF_TEST_CASE(test_persona_attr_restore_rejects_invalid_archive) {
    std::string valid_archive;
    ecf::save_as_string(valid_archive, PersonaAttr::create("alice"));

    auto replace = [](std::string text, const std::string& from, const std::string& to) {
        auto pos = text.find(from);
        ECF_REQUIRE(pos != std::string::npos);
        return text.replace(pos, from.size(), to);
    };

    for (const auto& archive : {replace(valid_archive, "\"alice\"", "\"1000\""),
                                replace(valid_archive, "\"alice\"", "\"-alice\""),
                                replace(valid_archive, "\"alice\"", "\"\""),
                                replace(valid_archive, "\"alice\"", "\"alice:ops\"")}) {
        PersonaAttr restored;
        ECF_CHECK_THROW(ecf::restore_from_string(archive, restored), std::runtime_error);
    }
}

///
/// @brief Verifies that writing a persona appends to the existing text without changing it.
///
ECF_TEST_CASE(test_persona_attr_write_appends) {
    std::string text = "task t\n  ";
    PersonaAttr::create("alice").write(text);

    ECF_CHECK_EQUAL(text, "task t\n  persona alice");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
