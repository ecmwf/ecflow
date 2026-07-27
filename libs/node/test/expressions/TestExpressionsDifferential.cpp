// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @brief Fast differential tests of the V1 and V2 expression parsers (T1 and T2).
///
/// The tests compare V1 (the reference) and V2 on:
///
///   - every token sequence of up to three tokens over the default alphabet (T1);
///   - a fixed-seed sample of weighted grammar-based random expressions and corpus mutations (T2).
///
/// Each input is classified with classify_against_specification() (ExpressionsQuirks.hpp):
///
///   - an expected deviation (a difference proposed by expression_spec.rst) or an open question does
///     not fail;
///   - an unexplained difference, or a missing required difference, fails.
///
/// Each failing input is listed with both outcomes, grouped by label. The test cases of
/// T_Harness check the comparison component itself: the structural dump, the causes, and the
/// isolation of crashes and timeouts in child processes.
///
/// The large configurable run is the executable p_expressions_differential.
///

#include <algorithm>
#include <csignal>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "ExpressionsDifferential.hpp"
#include "ExpressionsQuirks.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/test/scaffold/Naming.hpp"

using namespace ecf::test::expressions;

namespace {

///
/// @brief Maximum number of differing inputs listed in a failure message.
///
constexpr std::size_t k_max_listed = 50;

///
/// @brief Builds the failure report: at most k_max_listed inputs, grouped by cause, shortest first.
///
/// @param[in] differences The differences of the run.
/// @return The report.
///
std::string report(std::vector<Difference> differences) {
    std::map<std::string, std::vector<const Difference*>> by_cause;
    for (const auto& difference : differences) {
        by_cause[difference.classification.label].push_back(&difference);
    }
    const std::size_t per_cause = std::max<std::size_t>(1, k_max_listed / std::max<std::size_t>(1, by_cause.size()));

    std::ostringstream out;
    out << differences.size() << " input(s) fail: an unexplained difference, or a missing required difference\n";
    std::size_t listed = 0;
    for (auto& [cause, list] : by_cause) {
        std::sort(list.begin(), list.end(), [](const Difference* a, const Difference* b) {
            return a->input.size() != b->input.size() ? a->input.size() < b->input.size() : a->input < b->input;
        });
        out << "\n" << cause << ": " << list.size() << " input(s)\n";
        for (std::size_t i = 0; i < list.size() && i < per_cause && listed < k_max_listed; ++i, ++listed) {
            out << describe(*list[i]);
        }
    }
    if (listed < differences.size()) {
        out << "\n... and " << differences.size() - listed << " more\n";
    }
    return out.str();
}

///
/// @brief Runs the differential comparison over @p source and checks that every input is explained.
///
/// @details The inputs are classified with classify_against_specification(): an expected deviation or
/// an open question does not fail; an unexplained difference, or a missing required difference, does.
///
/// @param[in] source  The inputs.
/// @param[in] options The run options.
///
void check_no_difference(const InputSource& source, const RunOptions& options) {
    RunOptions classified = options;
    classified.classifier = classify_against_specification;

    std::vector<Difference> failures;
    const RunSummary summary = run_differential(source, classified, [&](const Difference& difference) {
        const Verdict verdict = difference.classification.verdict;
        if (verdict == Verdict::Unexplained || verdict == Verdict::MissingDeviation) {
            failures.push_back(difference);
        }
    });

    std::ostringstream counts;
    for (const auto& [label, count] : summary.count_by_label) {
        counts << "\n  " << label << ": " << count;
    }
    BOOST_TEST_MESSAGE("Compared " << summary.tested << " input(s), " << summary.differences << " difference(s), "
                                   << summary.failures << " failure(s)" << counts.str());
    BOOST_CHECK_GT(summary.tested, 0U);
    BOOST_CHECK_MESSAGE(failures.empty(), report(failures));
}

} // namespace

BOOST_AUTO_TEST_SUITE(U_ExpressionsDifferential)

//
// The comparison component
//

BOOST_AUTO_TEST_SUITE(T_Harness)

///
/// @brief Checks that the structural dump names the node kinds and leaf values of the AST.
///
BOOST_AUTO_TEST_CASE(test_structure_distinguishes_node_kinds) {
    ECF_NAME_THIS_TEST();

    const ParseOutcome division = parse_with_v1("1 / 2 == 0");
    BOOST_REQUIRE_EQUAL(to_string(division.kind), "accepted");
    BOOST_CHECK_EQUAL(division.structure, "top(equal(divide(integer{1},integer{2}),integer{0}))");

    const ParseOutcome state = parse_with_v1("/s/a == complete");
    BOOST_REQUIRE_EQUAL(to_string(state.kind), "accepted");
    BOOST_CHECK_EQUAL(state.structure, "top(equal(node{/s/a},node-state{complete}))");

    const ParseOutcome rejected = parse_with_v1("a ==");
    BOOST_CHECK_EQUAL(to_string(rejected.kind), "rejected");
    BOOST_CHECK(rejected.structure.empty());
}

///
/// @brief Checks the cause of a difference for each pair of outcome kinds, ignoring error texts.
///
BOOST_AUTO_TEST_CASE(test_difference_causes) {
    ECF_NAME_THIS_TEST();

    ParseOutcome accepted;
    accepted.kind      = OutcomeKind::Accepted;
    accepted.flat      = "1 / 2 == 0";
    accepted.bracketed = "(1 / 2 == 0)";
    accepted.structure = "top(equal(divide(integer{1},integer{2}),integer{0}))";

    ParseOutcome other_structure = accepted;
    other_structure.structure    = "top(equal(node{1/2},integer{0}))";

    ParseOutcome rejected;
    rejected.kind   = OutcomeKind::Rejected;
    rejected.detail = "an error text, which is not compared";

    ParseOutcome rejected_differently = rejected;
    rejected_differently.detail       = "another error text";

    ParseOutcome threw;
    threw.kind = OutcomeKind::Threw;

    ParseOutcome crashed;
    crashed.kind = OutcomeKind::Crashed;

    BOOST_CHECK_EQUAL(difference_cause(accepted, accepted), "");
    BOOST_CHECK_EQUAL(difference_cause(rejected, rejected_differently), "");
    BOOST_CHECK_EQUAL(difference_cause(accepted, other_structure), "AST structure differs");
    BOOST_CHECK_EQUAL(difference_cause(accepted, rejected), "V1 accepts, V2 rejects");
    BOOST_CHECK_EQUAL(difference_cause(rejected, accepted), "V1 rejects, V2 accepts");
    BOOST_CHECK_EQUAL(difference_cause(rejected, threw), "V2 exception");
    BOOST_CHECK_EQUAL(difference_cause(crashed, rejected), "V1 crash");
}

///
/// @brief Checks the spaced and glued variants of the exhaustive enumeration.
///
BOOST_AUTO_TEST_CASE(test_enumeration_variants) {
    ECF_NAME_THIS_TEST();

    const EnumerationSource source({"a", "(", "=="}, 2);
    std::vector<std::string> inputs;
    for (std::size_t i = 0; i < source.size(); ++i) {
        if (auto input = source.at(i)) {
            inputs.push_back(*input);
        }
    }

    // Length 1: 3 spaced, no glued variant; length 2: 9 spaced, 8 glued ("a a" cannot be glued).
    BOOST_CHECK_EQUAL(source.size(), 2U * (3U + 9U));
    BOOST_CHECK_EQUAL(inputs.size(), 3U + 9U + 8U);
    BOOST_CHECK(std::find(inputs.begin(), inputs.end(), "a ==") != inputs.end());
    BOOST_CHECK(std::find(inputs.begin(), inputs.end(), "a==") != inputs.end());
    BOOST_CHECK(std::find(inputs.begin(), inputs.end(), "a a") != inputs.end());
    BOOST_CHECK(std::find(inputs.begin(), inputs.end(), "aa") == inputs.end());
}

///
/// @brief Checks that the random source produces the same inputs for the same seed.
///
BOOST_AUTO_TEST_CASE(test_random_source_is_deterministic) {
    ECF_NAME_THIS_TEST();

    const RandomSource first(42, 100, {"a == complete"});
    const RandomSource second(42, 100, {"a == complete"});
    for (std::size_t i = 0; i < first.size(); ++i) {
        BOOST_CHECK_EQUAL(first.at(i).value(), second.at(i).value());
    }
}

///
/// @brief Checks that a crash and a timeout of one parser are isolated, attributed and do not stop the run.
///
BOOST_AUTO_TEST_CASE(test_crash_and_timeout_are_isolated) {
    ECF_NAME_THIS_TEST();

    // The reference crashes on "crash" and never ends on "hang"; the candidate is V1 itself.
    RunOptions options;
    options.jobs       = 2;
    options.batch_size = 3;
    options.timeout_ms = 200;
    options.reference  = [](const std::string& input) {
        if (input == "crash") {
            std::raise(SIGSEGV);
        }
        if (input == "hang") {
            for (volatile bool forever = true; forever;) {}
        }
        return parse_with_v1(input);
    };
    options.candidate = parse_with_v1;

    const ListSource source({"a == complete", "crash", "b == complete", "hang", "1 == 1", "c == complete", "1 <"});
    const RunSummary summary = run_differential(source, options);

    BOOST_CHECK_EQUAL(summary.tested, 7U);
    BOOST_CHECK_EQUAL(summary.differences, 2U);
    BOOST_CHECK_EQUAL(summary.count_by_cause.count("V1 crash"), 1U);
    BOOST_CHECK_EQUAL(summary.count_by_cause.count("V1 timeout"), 1U);
    if (summary.shortest_by_cause.count("V1 crash") == 1) {
        const Difference& crash = summary.shortest_by_cause.at("V1 crash");
        BOOST_CHECK_EQUAL(crash.input, "crash");
        BOOST_CHECK_EQUAL(to_string(crash.v2.kind), "rejected");
    }
}

///
/// @brief Checks that an expectation with an alternative kind matches either kind, and only those.
///
BOOST_AUTO_TEST_CASE(test_expectation_with_alternative_kind) {
    ECF_NAME_THIS_TEST();

    const ExpectedOutcome expected = crashed_or_rejected();
    BOOST_CHECK_EQUAL(describe(expected), "crashed or rejected");

    ParseOutcome actual;
    actual.kind = OutcomeKind::Crashed;
    BOOST_CHECK(expected.matches(actual));
    actual.kind = OutcomeKind::Rejected;
    BOOST_CHECK(expected.matches(actual));
    actual.kind = OutcomeKind::Accepted;
    BOOST_CHECK(!expected.matches(actual));
    actual.kind = OutcomeKind::TimedOut;
    BOOST_CHECK(!expected.matches(actual));

    // Without an alternative, only the kind itself matches.
    const ExpectedOutcome rejected_only{OutcomeKind::Rejected, {}};
    BOOST_CHECK_EQUAL(describe(rejected_only), "rejected");
    actual.kind = OutcomeKind::Crashed;
    BOOST_CHECK(!rejected_only.matches(actual));
}

BOOST_AUTO_TEST_SUITE_END()

//
// V1 against V2
//

BOOST_AUTO_TEST_SUITE(T_V1V2)

///
/// @brief Compares V1 and V2 on every sequence of up to three tokens of the default alphabet (T1).
///
BOOST_AUTO_TEST_CASE(test_exhaustive_enumeration) {
    ECF_NAME_THIS_TEST();

    RunOptions options;
    options.jobs       = 4;
    options.timeout_ms = 5000;
    check_no_difference(EnumerationSource(default_alphabet(), 3), options);
}

///
/// @brief Compares V1 and V2 on weighted random expressions and corpus mutations, fixed seed (T2).
///
BOOST_AUTO_TEST_CASE(test_weighted_random_generation) {
    ECF_NAME_THIS_TEST();

    const std::string corpus = ecf::File::test_data("libs/node/test/expressions/data/corpus.json", "expressions");
    RunOptions options;
    options.jobs       = 4;
    options.batch_size = 500;
    options.timeout_ms = 5000;
    check_no_difference(RandomSource(20261202, 5000, load_corpus_expressions(corpus)), options);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE_END()
