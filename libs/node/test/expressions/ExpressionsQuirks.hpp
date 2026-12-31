// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// @brief Catalogue of the cases where V1 and expression_spec.rst disagree, and their classification.
///
/// V2 follows the specification (docs/ug/user_manual/expression_spec.rst) where V1 disagrees with it. This
/// component:
///
///   - enumerates, class by class, the inputs on which the specification decides the outcome, with the
///     outcome recorded for V1 and the outcome required for V2 by the specification (the
///     catalogue);
///   - classifies the outcomes of a differential run against the same classes, so that a difference
///     required by the specification is counted as expected, and a missing one as a failure.
///
/// Each case of the catalogue is either:
///
///   - a DEVIATION: the recorded V1 outcome differs from the specification, so V1 and V2 differ;
///   - an AGREEMENT: V1 follows the specification, so V2 equals V1.
///
/// The user has confirmed the expected V2 outcomes of every class (QuirkClass::status).
///

#include <optional>
#include <string>
#include <vector>

#include "ExpressionsDifferential.hpp"

namespace ecf::test::expressions {

///
/// @brief Expected outcome of one parser on one catalogue input.
///
struct ExpectedOutcome
{
    OutcomeKind kind = OutcomeKind::Rejected;
    std::string structure; ///< Expected dump_structure(); compared only when @c kind is Accepted.

    ///
    /// @brief A second kind that also matches, for an outcome that depends on the platform.
    ///
    /// @details V1 crashes on some inputs through undefined behaviour; on other platforms (for example with
    /// musl, or with another compiler), V1 rejects the same inputs. Such a case records Crashed as @c kind
    /// and Rejected as @c alternative. The classification uses @c kind only.
    ///
    std::optional<OutcomeKind> alternative;

    ///
    /// @brief Tells whether an actual outcome matches this expectation.
    ///
    /// @param[in] actual The actual outcome.
    /// @return true when the actual kind equals @c kind and, for an accepted input, the structures are equal;
    ///         also true when the actual kind equals @c alternative.
    ///
    bool matches(const ParseOutcome& actual) const;

    ///
    /// @brief Builds a synthetic ParseOutcome holding this expectation (for the classification).
    ///
    /// @return The outcome, with the expected kind and structure.
    ///
    ParseOutcome as_outcome() const;
};

///
/// @brief Renders an expected outcome for a human reader.
///
/// @param[in] expected The expected outcome.
/// @return For example "rejected", "crashed or rejected" or "accepted top(...)".
///
std::string describe(const ExpectedOutcome& expected);

///
/// @brief Returns the expectation of an input on which V1 crashes on some platforms only.
///
/// @details The crash comes from undefined behaviour; on the other platforms, V1 rejects the input.
///
/// @return An expectation of kind Crashed, with Rejected as its alternative.
///
ExpectedOutcome crashed_or_rejected();

///
/// @brief One input of the catalogue, with the outcome recorded for V1 and required for V2.
///
struct QuirkCase
{
    std::string input;
    std::string item;   ///< Identifier of the class that the case illustrates.
    ExpectedOutcome v1; ///< Outcome of V1, recorded from V1 itself.
    ExpectedOutcome v2; ///< Outcome required for V2 by expression_spec.rst.

    ///
    /// @brief Tells whether the case is a DEVIATION (V1 differs from the specification).
    ///
    /// @return true for a DEVIATION, false for an AGREEMENT.
    ///
    bool is_deviation() const;
};

///
/// @brief A class of catalogue cases, tested by one test case of T_Quirks.
///
struct QuirkClass
{
    std::string id;    ///< For example "whitespace" or "and-chains".
    std::string title; ///< Short statement of the rule of the specification.
    std::string status =
        "proposed"; ///< Review status of the expected V2 outcomes: "proposed", or "confirmed" by the user.
    std::vector<QuirkCase> cases;
};

///
/// @brief Returns the whole catalogue, class by class.
///
/// @return The classes, in the order of the catalogue.
///
const std::vector<QuirkClass>& quirk_catalogue();

///
/// @brief Returns one class of the catalogue.
///
/// @param[in] id The identifier of the class, for example "whitespace".
/// @return The class.
/// @throws std::out_of_range when no class has the identifier.
///
const QuirkClass& quirk_class(const std::string& id);

///
/// @brief Checks every case of a class against the actual outcomes of V1 and V2.
///
/// @details The inputs are parsed by run_differential(), in forked children, so that a V1 crash is
/// recorded as an outcome. Each case is checked three times:
///
///   - V1 gives the recorded V1 outcome;
///   - V2 gives the outcome required by the specification;
///   - classify_against_specification() classifies the recorded V1 outcome and the required V2 outcome
///     as an expected deviation of the item of the case (DEVIATION), or as an agreement (AGREEMENT).
///
/// @param[in] quirks  The class to check.
/// @param[in] options Run options; the classifier and RunOptions::report_all are overridden.
/// @return One line per failed check; empty when every case holds.
///
std::vector<std::string> check_quirk_class(const QuirkClass& quirks, RunOptions options);

///
/// @brief Classifies the outcomes of V1 and V2 on one input against the specification.
///
/// @details The labels are:
///
///   - "expected deviation M<n>" for a difference required by the specification, where V2 gives the
///     outcome of the specification (Verdict::ExpectedDeviation);
///   - "missing deviation M<n>" when V1 shows a behaviour that the specification rejects or changes,
///     but V2 gives the same outcome as V1 (Verdict::MissingDeviation);
///   - "unexplained: <cause>" for any other difference (Verdict::Unexplained).
///
/// The predicates read the input text and the structure dumps; they recognise the deviations of the
/// catalogue, not every possible form of them.
///
/// @param[in] input The input.
/// @param[in] v1    Outcome of V1.
/// @param[in] v2    Outcome of V2.
/// @return The classification; Verdict::Agree when there is no difference and none is required.
///
Classification classify_against_specification(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2);

} // namespace ecf::test::expressions
