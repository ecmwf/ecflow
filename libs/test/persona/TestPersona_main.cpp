// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#define BOOST_TEST_MODULE TestPersona
#define BOOST_TEST_ALTERNATIVE_INIT_API
#define BOOST_TEST_NO_MAIN
#include <iostream>

#include <boost/test/included/unit_test.hpp>

#include "PersonaEnvironment.hpp"

///
/// @brief Runs the privileged tests, in the privileged test image only (see docker/README.md).
///
/// @details Elsewhere, the tests report themselves skipped. In the image, recognised by its marker variable or its
///          marker file, a missing prerequisite fails, and the tests are never skipped.
///
/// @param[in] argc The number of arguments, the options of Boost.Test.
/// @param[in] argv The arguments.
/// @return 77 (recorded by CTest as skipped) outside the image; 1 when the marker is set on another platform than
///         Linux or a prerequisite is missing; otherwise the result of Boost.Test (0 when every test passes).
///
int main(int argc, char* argv[]) {
    using namespace ecf::test::persona;

    if (!in_privileged_image()) {
        std::cout << "s_persona: skipped, as not running in the privileged test image (neither " << image_marker
                  << " is set, nor " << image_marker_file << " exists); see libs/test/persona/docker/README.md\n";
        return skipped_exit_status;
    }

#if defined(__linux__)
    if (const auto missing = missing_prerequisites(); !missing.empty()) {
        std::cerr << "s_persona: the privileged test image lacks the following prerequisites:\n";
        for (const auto& item : missing) {
            std::cerr << "  - " << item << "\n";
        }
        return 1;
    }

    // The servers and the clients of the tests are configured by the tests only: every inherited ecFlow setting is
    // removed, except those of the tests themselves (ECF_TEST_*)
    clear_inherited_ecflow_settings();

    return boost::unit_test::unit_test_main(&init_unit_test, argc, argv);
#else
    std::cerr << "s_persona: the privileged test image is a Linux image; the marker is set on another platform\n";
    return 1;
#endif
}
