// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <iostream>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/test/scaffold/Serialisation.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_Limit)

///
/// @brief Verifies the equality of limits, and that increment, decrement, reset and setValue keep the value and the set
///        of consuming paths up to date.
///
ECF_TEST_CASE(test_limit_basics) {
    {
        Limit empty;
        Limit empty2;
        ECF_CHECKM(empty == empty2, "Equality failed");

        Limit l1("name", 2);
        Limit l2("name", 2);
        ECF_CHECKM(l1 == l2, "Equality failed");

        Limit l3("name", 2);
        Limit l4("name", 4);
        ECF_CHECKM(!(l3 == l4), "Equality failed");
    }

    std::set<std::string> expected_empty_paths;
    std::set<std::string> expected_paths;

    Limit l1("name", 100);
    for (int i = 1; i < 10; i++) {
        std::string path = ecf::convert_to<std::string>(i);
        expected_paths.insert(path);
        l1.increment(1, path);
        ECF_CHECKM(l1.paths() == expected_paths, {"Expected paths not the same at ", i});
    }

    for (int i = 9; i >= 1; i--) {
        std::string path = ecf::convert_to<std::string>(i);
        l1.decrement(1, path);
        auto iter = expected_paths.find(path);
        expected_paths.erase(iter);

        if (l1.paths() != expected_paths) {
            std::cout << " Expected:";
            std::copy(expected_paths.begin(), expected_paths.end(), std::ostream_iterator<std::string>(std::cout, " "));
            std::cout << "    Found:";
            std::copy(l1.paths().begin(), l1.paths().end(), std::ostream_iterator<std::string>(std::cout, " "));
        }
        ECF_CHECKM(l1.paths() == expected_paths, {"Expected paths not the same at ", i});
    }

    expected_paths.insert("/a/b/c");
    l1.increment(1, "/a/b/c");
    ECF_CHECKM(l1.paths() == expected_paths, "Expected paths not the same");

    l1.decrement(1, "/a/b/c");
    ECF_CHECKM(l1.paths() == expected_empty_paths, "Expected paths not the same");
    ECF_CHECKM(l1.value() == 0, "Expected value to be 0");

    l1.increment(1, "/a/b/c");
    l1.increment(1, "/a/b/d");
    ECF_CHECKM(l1.paths().size() == 2, {"Expected 2 paths but found ", l1.paths().size()});
    ECF_CHECKM(l1.value() == 2, {"Expected value to be 2 but found ", l1.value()});
    l1.reset();
    ECF_CHECKM(l1.value() == 0, {"Expected value to be 0 after reset, but found ", l1.value()});
    ECF_CHECKM(l1.paths().size() == 0, {"Expected 0 paths after reset but found ", l1.paths().size()});

    l1.setValue(10);
    ECF_CHECKM(l1.value() == 10, {"Expected value to be 10, but found ", l1.value()});
    ECF_CHECKM(l1.paths().size() == 0, {"Expected 0 paths after reset but found ", l1.paths().size()});
}

///
/// @brief Verifies that incrementing a limit twice with the same path consumes a single token.
///
ECF_TEST_CASE(test_limit_increment) {
    Limit limit("name", 10);    // Limit of 10
    limit.increment(1, "path"); // consume 1 token

    ECF_CHECKM(limit.value() == 1, {"Expected increment to consume 1 token but it has consumed ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 1, {"Expected 1 task path but found ", limit.paths().size()});

    limit.increment(1, "path"); // Increment with same path, should *NOT* consume a token

    ECF_CHECKM(limit.value() == 1, {"Expected 1 token but it has consumed ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 1, {"Expected 1 task path but found ", limit.paths().size()});
}

///
/// @brief Verifies that a limit keeps counting the tokens consumed by distinct paths, even beyond its maximum.
///
ECF_TEST_CASE(test_limit_increment_2) {
    Limit limit("name", 10); // Limit of 10
    for (int i = 0; i < 20; i++) {
        // increment should keep increasing limit value, *EVEN* if over the limit. See ECFLOW-324
        std::string path = ecf::convert_to<std::string>(i);
        limit.increment(1, path);
        ECF_CHECKM(limit.value() == i + 1, {"Expected limit value of ", i + 1, " but found ", limit.value()});
    }
}

///
/// @brief Verifies that decrementing a limit with a path that holds no token changes neither the value nor the state
///        change number, and that the value never becomes negative.
///
ECF_TEST_CASE(test_limit_decrement) {
    Ecf::set_server(true); // needed to test state_change_numbers

    Limit limit("name", 10); // Limit of 10
    unsigned int expected_state_change_no = limit.state_change_no();

    limit.increment(1, "path");
    expected_state_change_no++; // consume 1 token, should increment state change no
    ECF_CHECKM(limit.value() == 1, {"Expected limit of value 1  but found ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 1, {"Expected 1 task path but found ", limit.paths().size()});
    ECF_CHECKM(limit.state_change_no() == expected_state_change_no,
               {"Expected increment to increase state change no, expected ",
                expected_state_change_no,
                " but found ",
                limit.state_change_no()});

    // Since 'path_x' is NOT in the list of paths stored by the limit, there should be NO change to state_change_no
    limit.decrement(1, "path_x");
    ECF_CHECKM(
        limit.value() == 1,
        {" decrement of path that does not exist, should not affect the Limit: Expected limit of value 1  but found ",
         limit.value()});
    ECF_CHECKM(limit.paths().size() == 1,
               {" decrement of path that does not exist, should not affect the Limit : Expected 1 task path but found ",
                limit.paths().size()});
    ECF_CHECKM(limit.state_change_no() == expected_state_change_no,
               {"Expected no change in state change no, expected ",
                expected_state_change_no,
                " but found ",
                limit.state_change_no()});

    // Multiple decrements should leave Limit of value = 0, and not a negative number
    limit.decrement(1, "path");
    expected_state_change_no++;
    ECF_CHECKM(limit.state_change_no() == expected_state_change_no,
               {"Expected decrement to increase state change no, expected ",
                expected_state_change_no,
                " but found ",
                limit.state_change_no()});

    // Since we have removed 'path' from the limit expect no further state changes
    limit.decrement(1, "path");
    limit.decrement(1, "path");
    limit.decrement(1, "path");
    ECF_CHECKM(limit.value() == 0, {"Expected limit of value 0  but found ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 0, {"Expected no task paths but found ", limit.paths().size()});
    ECF_CHECKM(limit.state_change_no() == expected_state_change_no,
               {"Expected no change to state change no, expected ",
                expected_state_change_no,
                " but found ",
                limit.state_change_no()});

    Ecf::set_server(false); // needed to test state_change_numbers
    // reset, to avoid effecting downstream tests
    Ecf::set_state_change_no(0);
    Ecf::set_modify_change_no(0);
}

///
/// @brief Verifies that setting a non-zero value on a limit keeps its paths, while setting it to zero clears them.
///
ECF_TEST_CASE(test_limit_set_value) {
    Limit limit("name", 10);     // Limit of 10
    limit.increment(1, "path");  // consume 1 token
    limit.increment(1, "path2"); // consume 1 token

    ECF_CHECKM(limit.value() == 2, {"Expected increment to consume 2 token but it has consumed ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 2, {"Expected 2 task paths but found ", limit.paths().size()});

    limit.setValue(4);
    ECF_CHECKM(limit.value() == 4, {"Expected setValue(4) but value found is: ", limit.value()});
    ECF_CHECKM(limit.paths().size() == 2, {"Expected 2 task paths but found ", limit.paths().size()});

    limit.setValue(0);
    ECF_CHECKM(limit.value() == 0, {"Expected setValue(0) but found ", limit.value()});
    ECF_CHECKM(limit.paths().empty(),
               {"Setting value to zero should clear the paths, but found ", limit.paths().size()});
}

// Globals used throughout the test
static std::string fileName = "testLimit.txt";

///
/// @brief Verifies that a default constructed limit survives a save and restore round trip.
///
ECF_TEST_CASE(test_LimitDefaultConstructor_serialisation) {
    doSaveAndRestore<Limit>(fileName);
}

///
/// @brief Verifies that a limit survives a save and restore round trip, both unused and with a value and consuming
///        paths.
///
ECF_TEST_CASE(test_Limit_serialisation) {
    Limit saved1("limitName", 100);
    doSaveAndRestore(fileName, saved1);

    std::set<std::string> paths;
    paths.insert("path1");
    paths.insert("path2");
    Limit saved2("limitName", 100, 10, paths);
    doSaveAndRestore(fileName, saved2);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
