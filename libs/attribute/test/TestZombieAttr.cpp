// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/attribute/ZombieAttr.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Attributes)

ECF_TEST_SUITE(T_ZombieAttr)

///
/// @brief Verifies that an omitted or non-positive zombie lifetime gives the default for the zombie type, while a
///        positive lifetime below the minimum is raised to the minimum.
///
ECF_TEST_CASE(test_zombie_attr) {
    {
        ZombieAttr ecf(ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        ECF_CHECKM(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                   {"expected ", ZombieAttr::default_ecf_zombie_life_time(), " but got ", ecf.zombie_lifetime()});

        ZombieAttr user(ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        ECF_CHECKM(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr path(ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        ECF_CHECKM(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                   "Zombie life time not as expected");
    }
    {
        int zombie_life_time = 0;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                   "Zombie life time not as expected");
    }
    {
        int zombie_life_time = -1;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                   "Zombie life time not as expected");
    }
    {
        int zombie_life_time = 29;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(ecf.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(), "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(user.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                   "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        ECF_CHECKM(path.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                   "Zombie life time not as expected");
    }
}

///
/// @brief Verifies that a parsed zombie attribute has the expected type, action and number of child commands, and uses
///        the default or minimum lifetime when appropriate.
///
ECF_TEST_CASE(test_zombie_attr_parsing) {
    {
        ZombieAttr zombie = ZombieAttr::create("user:fob::");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        ECF_CHECKM(zombie.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                   "Zombie life time not as expected");
        ECF_CHECKM(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("ecf:fail::");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::ECF, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FAIL, "action not as expected");
        ECF_CHECKM(zombie.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                   "Zombie life time not as expected");
        ECF_CHECKM(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("path:fail::");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::PATH, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FAIL, "action not as expected");
        ECF_CHECKM(zombie.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                   "Zombie life time not as expected");
        ECF_CHECKM(zombie.child_cmds().empty(), "Expected no children");
    }

    {
        ZombieAttr zombie = ZombieAttr::create("user:fob::29");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        ECF_CHECKM(zombie.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                   "Zombie life time < 60, should default to 60");
        ECF_CHECKM(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("user:fob:init:29");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        ECF_CHECKM(zombie.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                   "Zombie life time < 60, should default to 60");
        ECF_CHECKM(zombie.child_cmds().size() == 1, "Expected one child");
    }
}

///
/// @brief Verifies that empty fields of a zombie attribute keep the position of the later ones, that an empty action
///        means block, and that the last two fields are optional.
///
ECF_TEST_CASE(test_zombie_attr_parsing_keeps_empty_fields) {
    {
        // The action is empty, and the fields that follow keep their position
        ZombieAttr zombie = ZombieAttr::create("user::init,event:300");
        ECF_CHECKM(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::BLOCK, "action not as expected");
        ECF_REQUIRE_EQUAL(zombie.child_cmds().size(), 2u);
        ECF_CHECKM(zombie.child_cmds()[0] == ecf::Child::INIT, "First child command not as expected");
        ECF_CHECKM(zombie.child_cmds()[1] == ecf::Child::EVENT, "Second child command not as expected");
        ECF_CHECK_EQUAL(zombie.zombie_lifetime(), 300);
    }
    {
        ZombieAttr zombie = ZombieAttr::create("user:::300");
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::BLOCK, "action not as expected");
        ECF_CHECKM(zombie.child_cmds().empty(), "Expected no children");
        ECF_CHECK_EQUAL(zombie.zombie_lifetime(), 300);
    }

    // The last two fields are optional
    for (const std::string text : {"user:fob", "user:fob:", "user:fob::"}) {
        ZombieAttr zombie = ZombieAttr::create(text);
        ECF_CHECKM(zombie.action() == ecf::ZombieCtrlAction::FOB, {"action not as expected for ", text});
        ECF_CHECKM(zombie.child_cmds().empty(), {"Expected no children for ", text});
        ECF_CHECK_EQUAL(zombie.zombie_lifetime(), ZombieAttr::default_user_zombie_life_time());
    }
}

///
/// @brief Verifies that zombie attributes with too few or too many fields, a missing type or neither an action nor a
///        lifetime are refused with an error containing the expected text.
///
ECF_TEST_CASE(test_zombie_attr_parsing_refuses_invalid_number_of_fields) {
    // Each text is followed by the expected reason
    const std::vector<std::pair<std::string, std::string>> cases{
        {"", "Invalid zombie type"},
        {"user", "Invalid zombie type"},
        {":", "Invalid zombie type, expected one of"},
        {":fob::", "Invalid zombie type, expected one of"},
        {"user:", "User Action(fob,fail,remove,adopt,block) or lifetime must be specified"},
        {"user:::", "User Action(fob,fail,remove,adopt,block) or lifetime must be specified"},
        {"user:fob:::", "Invalid zombie tokens"},
        {"user:fob:init:300:", "Invalid zombie tokens"},
        {"user:fob:init:300:more", "Invalid zombie tokens"}};

    for (const auto& test_case : cases) {
        ECF_TEST_CONTEXT("Parsing '" << test_case.first << "'") {
            ECF_CHECK_EXCEPTION(
                ZombieAttr::create(test_case.first), std::runtime_error, [&test_case](const std::runtime_error& e) {
                    return std::string(e.what()).find(test_case.second) != std::string::npos;
                });
        }
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
