// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/node/Flag.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Flag)

///
/// @brief Verifies that each flag can be set, cleared and reset, and that the names of all the flags are printed in a
///        fixed order.
///
ECF_TEST_CASE(test_node_flags) {
    Flag flag;
    std::string expected_flags =
        "force_aborted,user_edit,task_aborted,edit_failed,ecfcmd_failed,killcmd_failed,statuscmd_failed,no_script,"
        "killed,status,late,message,by_rule,queue_limit,task_waiting,locked,zombie,no_reque,archived,restored,"
        "threshold,sigterm,log_error,checkpt_error,remote_error";

    /// Set the flags
    std::vector<Flag::Type> flag_list = Flag::list();
    for (auto& i : flag_list) {
        flag.set(i);
        ECF_REQUIREM(flag.is_set(i), "Expected flag to be set");
    }
    ECF_REQUIREM(flag.to_string() == expected_flags,
                 {"Expected string '", expected_flags, "' but found '", flag.to_string(), "'"});
    for (auto& i : flag_list) {
        ECF_REQUIREM(flag.is_set(i), "Expected flag to be set");
    }

    /// clears the flags
    for (auto& i : flag_list) {
        flag.clear(i);
        ECF_REQUIREM(!flag.is_set(i), "Expected flag to be clear");
    }
    for (auto& i : flag_list) {
        ECF_REQUIREM(!flag.is_set(i), "Expected flag to be clear");
    }

    /// set all flags
    for (auto& i : flag_list) {
        flag.set(i);
    }

    // reset, all flags should be clear
    flag.reset();
    for (auto& i : flag_list) {
        ECF_REQUIREM(!flag.is_set(i), "Expected flag to be clear");
    }
}

///
/// @brief Verifies that parsing the printed names of all the flags gives the same flags.
///
ECF_TEST_CASE(test_node_flags_parsing) {
    /// Set the flags
    Flag flag;
    std::vector<Flag::Type> flag_list = Flag::list();
    for (auto& i : flag_list) {
        flag.set(i);
    }

    Flag flag2;
    flag2.set_flag(flag.to_string());
    ECF_REQUIREM(flag == flag2, {"Flags should be equal.\nflag1:", flag.to_string(), "\nflag2:", flag2.to_string()});
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
