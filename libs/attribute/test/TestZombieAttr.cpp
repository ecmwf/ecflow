// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ecflow/attribute/ZombieAttr.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf;

BOOST_AUTO_TEST_SUITE(U_Attributes)

BOOST_AUTO_TEST_SUITE(T_ZombieAttr)

BOOST_AUTO_TEST_CASE(test_zombie_attr) {
    ECF_NAME_THIS_TEST();

    {
        ZombieAttr ecf(ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        BOOST_CHECK_MESSAGE(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                            "expected " << ZombieAttr::default_ecf_zombie_life_time() << " but got "
                                        << ecf.zombie_lifetime());

        ZombieAttr user(ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        BOOST_CHECK_MESSAGE(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr path(ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL);
        BOOST_CHECK_MESSAGE(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                            "Zombie life time not as expected");
    }
    {
        int zombie_life_time = 0;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                            "Zombie life time not as expected");
    }
    {
        int zombie_life_time = -1;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(ecf.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(user.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(path.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                            "Zombie life time not as expected");
    }
    {
        int zombie_life_time = 29;
        ZombieAttr ecf(
            ecf::Child::ECF, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(ecf.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr user(
            ecf::Child::USER, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(user.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                            "Zombie life time not as expected");

        ZombieAttr path(
            ecf::Child::PATH, std::vector<ecf::Child::CmdType>(), ecf::ZombieCtrlAction::FAIL, zombie_life_time);
        BOOST_CHECK_MESSAGE(path.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                            "Zombie life time not as expected");
    }
}

BOOST_AUTO_TEST_CASE(test_zombie_attr_parsing) {
    ECF_NAME_THIS_TEST();

    {
        ZombieAttr zombie = ZombieAttr::create("user:fob::");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.zombie_lifetime() == ZombieAttr::default_user_zombie_life_time(),
                            "Zombie life time not as expected");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("ecf:fail::");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::ECF, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FAIL, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.zombie_lifetime() == ZombieAttr::default_ecf_zombie_life_time(),
                            "Zombie life time not as expected");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("path:fail::");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::PATH, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FAIL, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.zombie_lifetime() == ZombieAttr::default_path_zombie_life_time(),
                            "Zombie life time not as expected");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children");
    }

    {
        ZombieAttr zombie = ZombieAttr::create("user:fob::29");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                            "Zombie life time < 60, should default to 60");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children");
    }
    {
        ZombieAttr zombie = ZombieAttr::create("user:fob:init:29");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.zombie_lifetime() == ZombieAttr::minimum_zombie_life_time(),
                            "Zombie life time < 60, should default to 60");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().size() == 1, "Expected one child");
    }
}

BOOST_AUTO_TEST_CASE(test_zombie_attr_parsing_keeps_empty_fields) {
    ECF_NAME_THIS_TEST();

    {
        // The action is empty, and the fields that follow keep their position
        ZombieAttr zombie = ZombieAttr::create("user::init,event:300");
        BOOST_CHECK_MESSAGE(zombie.zombie_type() == ecf::Child::USER, "Type not as expected");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::BLOCK, "action not as expected");
        BOOST_REQUIRE_EQUAL(zombie.child_cmds().size(), 2u);
        BOOST_CHECK_MESSAGE(zombie.child_cmds()[0] == ecf::Child::INIT, "First child command not as expected");
        BOOST_CHECK_MESSAGE(zombie.child_cmds()[1] == ecf::Child::EVENT, "Second child command not as expected");
        BOOST_CHECK_EQUAL(zombie.zombie_lifetime(), 300);
    }
    {
        ZombieAttr zombie = ZombieAttr::create("user:::300");
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::BLOCK, "action not as expected");
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children");
        BOOST_CHECK_EQUAL(zombie.zombie_lifetime(), 300);
    }

    // The last two fields are optional
    for (const std::string text : {"user:fob", "user:fob:", "user:fob::"}) {
        ZombieAttr zombie = ZombieAttr::create(text);
        BOOST_CHECK_MESSAGE(zombie.action() == ecf::ZombieCtrlAction::FOB, "action not as expected for " << text);
        BOOST_CHECK_MESSAGE(zombie.child_cmds().empty(), "Expected no children for " << text);
        BOOST_CHECK_EQUAL(zombie.zombie_lifetime(), ZombieAttr::default_user_zombie_life_time());
    }
}

BOOST_AUTO_TEST_CASE(test_zombie_attr_parsing_refuses_invalid_number_of_fields) {
    ECF_NAME_THIS_TEST();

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
        BOOST_TEST_CONTEXT("Parsing '" << test_case.first << "'") {
            BOOST_CHECK_EXCEPTION(
                ZombieAttr::create(test_case.first), std::runtime_error, [&test_case](const std::runtime_error& e) {
                    return std::string(e.what()).find(test_case.second) != std::string::npos;
                });
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
