// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <stdexcept>
#include <string>

#include <boost/test/unit_test.hpp>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"

using namespace ecf;
using namespace ecf::test::scaffold;

BOOST_AUTO_TEST_SUITE(U_Attributes)

BOOST_AUTO_TEST_SUITE(T_PersonaAttr)

BOOST_AUTO_TEST_CASE(test_persona_attr_holds_a_user) {
    ECF_NAME_THIS_TEST();

    auto persona = PersonaAttr::create("alice");

    BOOST_CHECK_EQUAL(persona.user(), "alice");
    BOOST_CHECK_EQUAL(persona.toString(), "persona alice");
}

BOOST_AUTO_TEST_CASE(test_persona_attr_valid_names) {
    ECF_NAME_THIS_TEST();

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
        BOOST_CHECK_MESSAGE(PersonaAttr::is_valid(value), "Expected '" << value << "' to be valid");
        BOOST_CHECK_NO_THROW(PersonaAttr::create(value));
        BOOST_CHECK_EQUAL(PersonaAttr::create(value).user(), value);
    }
}

BOOST_AUTO_TEST_CASE(test_persona_attr_invalid_names) {
    ECF_NAME_THIS_TEST();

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
        BOOST_CHECK_MESSAGE(!PersonaAttr::is_valid(value), "Expected '" << value << "' to be invalid");
        try {
            (void)PersonaAttr::create(value);
            BOOST_ERROR("Expected an exception for '" << value << "'");
        }
        catch (const std::runtime_error& e) {
            const std::string msg = e.what();
            BOOST_CHECK_MESSAGE(msg.find("'" + value + "'") != std::string::npos,
                                "Expected the message to name the value '" << value << "', got: " << msg);
        }
    }
}

BOOST_AUTO_TEST_CASE(test_persona_attr_equality) {
    ECF_NAME_THIS_TEST();

    BOOST_CHECK(PersonaAttr::create("alice") == PersonaAttr::create("alice"));
    BOOST_CHECK(!(PersonaAttr::create("alice") == PersonaAttr::create("bob")));
    BOOST_CHECK(!(PersonaAttr::create("alice") == PersonaAttr::create("Alice")));
}

BOOST_AUTO_TEST_CASE(test_persona_attr_serialisation) {
    ECF_NAME_THIS_TEST();

    doSaveAndRestore(AutomaticFileLocation{std::string{"persona_attr"}}.path().string(), PersonaAttr::create("alice"));
}

BOOST_AUTO_TEST_CASE(test_persona_attr_restore_rejects_invalid_archive) {
    ECF_NAME_THIS_TEST();

    std::string valid_archive;
    ecf::save_as_string(valid_archive, PersonaAttr::create("alice"));

    auto replace = [](std::string text, const std::string& from, const std::string& to) {
        auto pos = text.find(from);
        BOOST_REQUIRE(pos != std::string::npos);
        return text.replace(pos, from.size(), to);
    };

    for (const auto& archive : {replace(valid_archive, "\"alice\"", "\"1000\""),
                                replace(valid_archive, "\"alice\"", "\"-alice\""),
                                replace(valid_archive, "\"alice\"", "\"\""),
                                replace(valid_archive, "\"alice\"", "\"alice:ops\"")}) {
        PersonaAttr restored;
        BOOST_CHECK_THROW(ecf::restore_from_string(archive, restored), std::runtime_error);
    }
}

BOOST_AUTO_TEST_CASE(test_persona_attr_write_appends) {
    ECF_NAME_THIS_TEST();

    std::string text = "task t\n  ";
    PersonaAttr::create("alice").write(text);

    BOOST_CHECK_EQUAL(text, "task t\n  persona alice");
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
