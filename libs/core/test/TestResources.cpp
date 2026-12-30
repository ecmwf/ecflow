// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <iomanip>
#include <iostream>
#include <string>

#include "ecflow/core/resources/Machine.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Resources)

///
/// @brief Verifies the name, the unit and the printed form of named values that are empty, signed, unsigned or
///        floating-point.
///
ECF_TEST_CASE(can_create_named_values) {
    using namespace ecf::resources;

    auto display = [](const NamedValue& v) {
        std::ostringstream ss;

        ss << std::fixed << std::setprecision(2) << v;
        return ss.str();
    };

    {
        NamedValue empty;
        ECF_CHECK(empty.name() == "");
        ECF_CHECK(empty.unit() == "");
        std::cout << empty << std::endl;
        ECF_CHECK(display(empty) == "0");
    }

    {
        NamedValue v("a", int32_t{-42}, "X");
        ECF_CHECK(v.name() == "a");
        ECF_CHECK(v.unit() == "X");
        ECF_CHECK(display(v) == "-42");
    }

    {
        NamedValue v("b", uint32_t{42}, "Y");
        ECF_CHECK(v.name() == "b");
        ECF_CHECK(v.unit() == "Y");
        ECF_CHECK(display(v) == "42");
    }

    {
        NamedValue v("c", int64_t{-42});
        ECF_CHECK(v.name() == "c");
        ECF_CHECK(v.unit() == "");
        ECF_CHECK(display(v) == "-42");
    }

    {
        NamedValue v("d", uint64_t{42});
        ECF_CHECK(v.name() == "d");
        ECF_CHECK(v.unit() == "");
        ECF_CHECK(display(v) == "42");
    }

    {
        NamedValue v("e", double{3.14}, "Z");
        ECF_CHECK(v.name() == "e");
        ECF_CHECK(v.unit() == "Z");
        ECF_CHECK(display(v) == "3.14");
    }
}

///
/// @brief Verifies that a process meter returns by name each measure given to its builder, with memory in MB, and page
///        and allocator sizes in kB.
///
ECF_TEST_CASE(can_create_process_meter) {
    using namespace ecf::resources;

    auto meter = ProcessMeter::make()
                     .with_pid(ProcessMeter::pid_t{12345})
                     .with_maximum_memory(ProcessMeter::memory_t{1024})
                     .with_virtual_memory(ProcessMeter::memory_t{1024 * 1024})
                     .with_resident_memory(ProcessMeter::memory_t{1024 * 1024 * 1024})
                     .with_page_size(ProcessMeter::page_size_t{4096})
                     .with_arena_memory(ProcessMeter::page_size_t{2048})
                     .with_tracked_memory(ProcessMeter::page_size_t{2049})
                     .with_freed_memory(ProcessMeter::page_size_t{2050})
                     .with_n_cpu_online(ProcessMeter::n_cpu_t{1})
                     .with_n_cpu_maximum(ProcessMeter::n_cpu_t{2})
                     .with_n_threads(ProcessMeter::n_threads_t{16});

    ECF_REQUIRE(meter.get("pid").has_value());
    ECF_CHECK(meter.get("pid").value() == ProcessMeter::pid_t{12345});

    ECF_REQUIRE(meter.get("maximum_memory_available").has_value());
    ECF_CHECK(meter.get("maximum_memory_available").value() == ProcessMeter::memory_t{1024});
    ECF_CHECK(meter.get("maximum_memory_available").value().unit() == "MB");

    ECF_REQUIRE(meter.get("virtual_memory_used").has_value());
    ECF_CHECK(meter.get("virtual_memory_used").value() == ProcessMeter::memory_t{1024 * 1024});
    ECF_CHECK(meter.get("virtual_memory_used").value().unit() == "MB");

    ECF_REQUIRE(meter.get("resident_memory_used").has_value());
    ECF_CHECK(meter.get("resident_memory_used").value() == ProcessMeter::memory_t{1024 * 1024 * 1024});
    ECF_CHECK(meter.get("resident_memory_used").value().unit() == "MB");

    ECF_REQUIRE(meter.get("page_size").has_value());
    ECF_CHECK(meter.get("page_size").value() == ProcessMeter::page_size_t{4096});
    ECF_CHECK(meter.get("page_size").value().unit() == "kB");

    ECF_REQUIRE(meter.get("arena_memory").has_value());
    ECF_CHECK(meter.get("arena_memory").value() == ProcessMeter::page_size_t{2048});
    ECF_CHECK(meter.get("arena_memory").value().unit() == "kB");

    ECF_REQUIRE(meter.get("tracked_memory").has_value());
    ECF_CHECK(meter.get("tracked_memory").value() == ProcessMeter::page_size_t{2049});
    ECF_CHECK(meter.get("tracked_memory").value().unit() == "kB");

    ECF_REQUIRE(meter.get("freed_memory").has_value());
    ECF_CHECK(meter.get("freed_memory").value() == ProcessMeter::page_size_t{2050});
    ECF_CHECK(meter.get("freed_memory").value().unit() == "kB");

    ECF_REQUIRE(meter.get("n_cpu_online").has_value());
    ECF_CHECK(meter.get("n_cpu_online").value() == ProcessMeter::n_cpu_t{1});

    ECF_REQUIRE(meter.get("n_cpu_maximum").has_value());
    ECF_CHECK(meter.get("n_cpu_maximum").value() == ProcessMeter::n_cpu_t{2});

    ECF_REQUIRE(meter.get("n_threads").has_value());
    ECF_CHECK(meter.get("n_threads").value() == ProcessMeter::n_threads_t{16});
}

///
/// @brief Verifies that the meter of the running process gives plausible values, has the allocator measures only where
///        mallinfo exists, and has no unknown measure.
///
ECF_TEST_CASE(can_measure_process_resources) {
    using namespace ecf::resources;

    try {
        auto m = Machine::make();

        auto meter = m.get_process_meter();

        ECF_REQUIRE(!meter.get("unknown").has_value());

        ECF_REQUIRE(meter.get("pid").has_value());
        ECF_CHECK(meter.get("pid").value() > ProcessMeter::pid_t{0});

        ECF_REQUIRE(meter.get("maximum_memory_available").has_value());
        ECF_CHECK(meter.get("maximum_memory_available").value() > ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("maximum_memory_available").value().unit() == "MB");

        ECF_REQUIRE(meter.get("virtual_memory_used").has_value());
        ECF_CHECK(meter.get("virtual_memory_used").value() > ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("virtual_memory_used").value().unit() == "MB");

        ECF_REQUIRE(meter.get("resident_memory_used").has_value());
        // Note:
        // The following is only checked to ensure it is non-negative. This is necessary as, unfortunately,
        // in some scopes (e.g. AG complex), the value is 0 even though the process is of course using memory.
        ECF_CHECK(meter.get("resident_memory_used").value() >= ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("resident_memory_used").value().unit() == "MB");

        ECF_REQUIRE(meter.get("page_size").has_value());
        ECF_CHECK(meter.get("page_size").value() > ProcessMeter::page_size_t{0});
        ECF_CHECK(meter.get("page_size").value().unit() == "kB");

        ECF_REQUIRE(meter.get("n_cpu_online").has_value());
        ECF_CHECK(meter.get("n_cpu_online").value() > ProcessMeter::n_cpu_t{0});

        ECF_REQUIRE(meter.get("n_cpu_maximum").has_value());
        ECF_CHECK(meter.get("n_cpu_maximum").value() > ProcessMeter::n_cpu_t{0});

        ECF_REQUIRE(meter.get("n_threads").has_value());
        ECF_CHECK(meter.get("n_threads").value() > ProcessMeter::n_threads_t{0});

#if defined(HAVE_MALLINFO) || defined(HAVE_MALLINFO2)

        ECF_REQUIRE(meter.get("arena_memory").has_value());
        ECF_CHECK(meter.get("arena_memory").value() > ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("arena_memory").value().unit() == "kB");

        ECF_REQUIRE(meter.get("tracked_memory").has_value());
        ECF_CHECK(meter.get("tracked_memory").value() > ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("tracked_memory").value().unit() == "kB");

        ECF_REQUIRE(meter.get("freed_memory").has_value());
        ECF_CHECK(meter.get("freed_memory").value() > ProcessMeter::memory_t{0});
        ECF_CHECK(meter.get("freed_memory").value().unit() == "kB");

#else

        ECF_REQUIRE(!meter.get("arena_memory").has_value());
        ECF_REQUIRE(!meter.get("tracked_memory").has_value());
        ECF_REQUIRE(!meter.get("freed_memory").has_value());

#endif
    }
    catch (std::exception& e) {
        ECF_FAIL("Unexpected exception:" << e.what());
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
