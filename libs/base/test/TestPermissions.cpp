// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/server/AuthorisationService.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Base)

ECF_TEST_SUITE(T_Perms)

///
/// @brief Verifies that a test file with an automatic name exists during the life of its object, and is removed
///        afterwards.
///
ECF_TEST_CASE(test_file_automatic_name_exists) {
    using namespace ecf::test::scaffold;

    std::vector<fs::path> paths;
    for (int i = 0; i < 10; i++) {
        WithTestFile file;

        auto path = fs::absolute(file.path());
        paths.push_back(path);

        ECF_CHECK(fs::exists(path));
    }
    for (const auto& path : paths) {
        ECF_CHECK(!fs::exists(path));
    }
}

///
/// @brief Verifies that a test file with an automatic name built from a given prefix exists during the life of its
///        object, and is removed afterwards.
///
ECF_TEST_CASE(test_file_automatic_prefix_name_exists) {
    using namespace ecf::test::scaffold;

    std::vector<fs::path> paths;
    for (int i = 0; i < 10; i++) {
        auto prefix = "test_file_" + std::to_string(i);
        WithTestFile file{AutomaticTestFile{prefix}};

        auto path = file.path();
        paths.push_back(path);

        ECF_CHECK(fs::exists(path));
    }
    for (const auto& path : paths) {
        ECF_CHECK(!fs::exists(path));
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
