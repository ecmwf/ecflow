// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iostream>

#include "ecflow/client/Rtt.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(S_Client)

ECF_TEST_SUITE(T_Rtt)

///
/// @brief Verifies that the analysis of the round trip times of a log file matches the reference file.
///
ECF_TEST_CASE(test_client_invoker_round_trip_times) {
    std::string root_path = File::test_data("libs/client/test/data/", "libs/client");

    /// Open file rtt.dat and compute average round trip times
    std::string result = Rtt::analysis(root_path + "rtt.dat");
    // cout << result << "\n";

    /// generated a file with results
    std::string errorMsg;
    std::string generated_file = root_path + "rtt_analysis.dat";
    ECF_CHECKM(File::create(generated_file, result, errorMsg), errorMsg);

    /// Compare with a reference file
    std::vector<std::string> ignoreVec;
    errorMsg.clear();
    std::string diffs = File::diff(generated_file, root_path + "ref_analysis.dat", ignoreVec, errorMsg);
    ECF_CHECKM(diffs.empty(), {diffs, "\n", errorMsg});

    if (diffs.empty()) {
        fs::remove(generated_file);
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
