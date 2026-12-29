// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <fstream>
#include <regex>
#include <string>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Filesystem.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Filesystem)

ECF_TEST_CASE(test_unique_path_filename_pattern) {
    auto pattern = std::string{"ecflow_test_%%%%-%%%%-%%%%-%%"};
    auto path    = ecf::fsx::unique_path(pattern);

    std::regex re{"ecflow_test_[A-F0-9]{4}-[A-F0-9]{4}-[A-F0-9]{4}-[A-F0-9]{2}"};
    ECF_CHECK(std::regex_match(path.native(), re));
}

ECF_TEST_CASE(test_unique_path_filepath_pattern) {
    auto pattern = std::string{"/path/to/ecflow_test_%%%%%%-%%%%%%"};
    auto path    = ecf::fsx::unique_path(pattern);

    std::regex re{"/path/to/ecflow_test_[A-F0-9]{6}-[A-F0-9]{6}"};
    ECF_CHECK(std::regex_match(path.native(), re));
}

ECF_TEST_CASE(test_last_write_time) {
    std::string path = ecf::File::test_data("libs/core/test/data/test_write_time.txt", "libs/core");

    // Store something to set the last write time
    {
        std::ofstream content(path.c_str());
        content << "some content...";
    }

    auto expected = std::chrono::system_clock::now();
    auto actual   = ecf::fsx::last_write_time(path);

    using period = std::chrono::microseconds;
    auto diff    = std::chrono::duration_cast<period>(actual.time_since_epoch()) -
                std::chrono::duration_cast<period>(expected.time_since_epoch());

    // Check if within 0.2 seconds
    ECF_CHECK(diff < std::chrono::milliseconds(200));

    fs::remove(path);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
