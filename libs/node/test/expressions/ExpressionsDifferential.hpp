// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// @brief Differential comparison of the V1 and V2 expression parsers.
///
/// The component parses each input with a reference parser (by default V1) and a candidate parser
/// (by default V2), with the ExprDuplicate cache flushed before each parse, and compares:
///
///   - the outcome: accepted, rejected, exception escaping doParse, crash or timeout;
///   - print_flat, plain and bracketed;
///   - a typed structural dump of the AST (node kinds and leaf values).
///
/// Error message texts are not compared.
///
/// The inputs come from an InputSource, which produces the input of a given index on demand:
///
///   - EnumerationSource: every token sequence up to a maximum length over an alphabet (T1);
///   - RandomSource: weighted grammar-based random expressions and corpus mutations (T2).
///
/// The runner parses the inputs in forked child processes, so that a crash or a timeout of either
/// parser is isolated and reported as an outcome instead of aborting the run. Parallelism uses
/// processes, since ExprDuplicate is a non-thread-safe static.
///

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class Ast;

namespace ecf::test::expressions {

///
/// @brief Classifies the result of parsing one input with one parser.
///
enum class OutcomeKind : std::uint8_t {
    Accepted,           ///< doParse returned true and an AST is available.
    AcceptedWithoutAst, ///< doParse returned true, but no AST is available.
    Rejected,           ///< doParse returned false.
    Threw,              ///< An exception escaped doParse.
    Crashed,            ///< The process parsing the input was terminated by a signal.
    TimedOut,           ///< The parse did not finish within the per-input timeout.
    NotRun              ///< The parser was not run.
};

///
/// @brief Returns the lower-case name of an outcome kind, as used in reports.
///
/// @param[in] kind The outcome kind.
/// @return The name, for example "accepted" or "crashed".
///
const char* to_string(OutcomeKind kind);

///
/// @brief Captures the observable result of parsing one input with one parser.
///
struct ParseOutcome
{
    OutcomeKind kind = OutcomeKind::NotRun;
    std::string flat;      ///< print_flat(add_brackets=false); empty unless accepted.
    std::string bracketed; ///< print_flat(add_brackets=true); empty unless accepted.
    std::string structure; ///< Typed structural dump of the AST; empty unless accepted.
    std::string detail;    ///< Exception text, or the signal of a crash; never compared.

    bool operator==(const ParseOutcome& other) const;
};

///
/// @brief Signature of a function that parses one input and returns its outcome.
///
using ParseFunction = std::function<ParseOutcome(const std::string&)>;

///
/// @brief Parses @p input with ecf::expression::v1::ExprParser, the cache flushed first.
///
/// @param[in] input The expression text.
/// @return The outcome; an escaping exception is recorded as OutcomeKind::Threw.
///
ParseOutcome parse_with_v1(const std::string& input);

///
/// @brief Parses @p input with ecf::expression::v2::ExprParser, the cache flushed first.
///
/// @param[in] input The expression text.
/// @return The outcome; an escaping exception is recorded as OutcomeKind::Threw.
///
ParseOutcome parse_with_v2(const std::string& input);

///
/// @brief Renders a typed structural dump of an AST.
///
/// @details Each operator is rendered as its type followed by its operands in parentheses, and each
/// leaf as its type followed by its value in braces, for example
/// "top(less-than(divide(integer{1},integer{2}),integer{3}))". Two ASTs that print identically
/// but differ in their node kinds, such as node{1/2} and divide(integer{1},integer{2}), have
/// different dumps.
///
/// @param[in] ast The root of the tree; nullptr is rendered as "null".
/// @return The dump.
///
std::string dump_structure(const Ast* ast);

///
/// @brief Names the cause of a difference between the outcomes of the reference and the candidate.
///
/// @details The causes, in order of precedence, are: "V1 crash", "V2 crash", "V1 timeout",
/// "V2 timeout", "V1 exception", "V2 exception", "V1 accepts, V2 rejects", "V1 rejects, V2 accepts",
/// "AST structure differs", "flat rendering differs", "bracketed rendering differs" and
/// "accepted without AST".
///
/// @param[in] v1 Outcome of the reference parser.
/// @param[in] v2 Outcome of the candidate parser.
/// @return The cause, or an empty string when the outcomes are equivalent.
///
std::string difference_cause(const ParseOutcome& v1, const ParseOutcome& v2);

///
/// @brief Classifies an input against the expected relation between the reference and the candidate.
///
enum class Verdict : std::uint8_t {
    Agree,             ///< No difference, and none is required.
    ExpectedDeviation, ///< A difference required by the specification (see ExpressionsQuirks.hpp).
    Open,              ///< A difference on a case left open by the specification; reported, not a failure.
    Unexplained,       ///< A difference that no expected deviation explains; a failure.
    MissingDeviation   ///< No difference, where the specification requires one; a failure.
};

///
/// @brief Returns the lower-case name of a verdict, as used in reports.
///
/// @param[in] verdict The verdict.
/// @return The name, for example "expected deviation".
///
const char* to_string(Verdict verdict);

///
/// @brief Holds the verdict on one input and the label under which it is counted.
///
struct Classification
{
    Verdict verdict = Verdict::Agree;
    std::string label; ///< For example "expected deviation whitespace" or "unexplained: V2 crash".
};

///
/// @brief Signature of a function that classifies the outcomes of the two parsers on one input.
///
using Classifier =
    std::function<Classification(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2)>;

///
/// @brief Classifies without any expected deviation: every difference is unexplained.
///
/// @param[in] input The input; unused.
/// @param[in] v1    Outcome of the reference parser.
/// @param[in] v2    Outcome of the candidate parser.
/// @return Verdict::Agree without a difference, otherwise Verdict::Unexplained labelled with the cause.
///
Classification classify_plainly(const std::string& input, const ParseOutcome& v1, const ParseOutcome& v2);

///
/// @brief Escapes control characters, tabs, backslashes and non-ASCII bytes of @p text.
///
/// @param[in] text Any byte string.
/// @return The text with \\t, \\n, \\r, \\\\ and \\xHH escapes, suitable for one TSV field.
///
std::string escape(const std::string& text);

///
/// @brief Produces the inputs of a differential run by index.
///
/// @details Every input is a pure function of its index, so that child processes generate their
/// own inputs and the parent can regenerate any input for reporting.
///
class InputSource {
public:
    virtual ~InputSource() = default;

    ///
    /// @brief Returns the number of indices of the source.
    ///
    /// @return The number of indices; some of them can be skipped (see at()).
    ///
    virtual std::size_t size() const = 0;

    ///
    /// @brief Returns the input of index @p index.
    ///
    /// @param[in] index An index below size().
    /// @return The input, or std::nullopt when the index produces no input (for example a glued
    ///         variant identical to the spaced one).
    ///
    virtual std::optional<std::string> at(std::size_t index) const = 0;
};

///
/// @brief Serves a fixed list of inputs.
///
class ListSource : public InputSource {
public:
    ///
    /// @brief Constructs the source.
    ///
    /// @param[in] inputs The inputs, served in order.
    ///
    explicit ListSource(std::vector<std::string> inputs)
        : inputs_(std::move(inputs)) {}

    std::size_t size() const override { return inputs_.size(); }
    std::optional<std::string> at(std::size_t index) const override { return inputs_[index]; }

private:
    std::vector<std::string> inputs_;
};

///
/// @brief Reverses escape(): decodes \\t, \\n, \\r, \\\\ and \\xHH escapes.
///
/// @param[in] text Escaped text.
/// @return The decoded bytes; an unknown escape is kept as written.
///
std::string unescape(const std::string& text);

///
/// @brief Returns the default token alphabet of the exhaustive enumeration.
///
/// @return Names (including keyword-shaped ones), paths, variables, not/!/~, and/or/&&/||,
///         parentheses, comparison operators, states, integers, + and /.
///
std::vector<std::string> default_alphabet();

///
/// @brief Enumerates every token sequence of length 1 to a maximum length over an alphabet (T1).
///
/// @details Each sequence is produced in two variants:
///
///   - the tokens joined with single spaces;
///   - the tokens glued, keeping a space only between two word characters (letters, digits, _);
///     this variant is skipped when it equals the spaced one.
///
class EnumerationSource : public InputSource {
public:
    ///
    /// @brief Constructs the enumeration.
    ///
    /// @param[in] alphabet   The tokens; must be non-empty.
    /// @param[in] max_length The maximum number of tokens of a sequence.
    ///
    EnumerationSource(std::vector<std::string> alphabet, std::size_t max_length);

    std::size_t size() const override;
    std::optional<std::string> at(std::size_t index) const override;

private:
    std::vector<std::string> alphabet_;
    std::vector<std::size_t> offsets_; ///< First index of each length (spaced and glued variants).
};

///
/// @brief Generates weighted grammar-based random expressions and corpus mutations (T2).
///
/// @details The input of each index is generated from a generator seeded with the pair (seed, index).
/// The mix is:
///
///   - grammar-based expressions weighted towards boolean structure: not/!/~ applied to comparisons
///     and to groups, mixed and/or, groups, chained comparisons, glued tokens;
///   - deeply nested groups and negations;
///   - long and/or chains;
///   - mutations (token and character level) of the given corpus, when it is not empty.
///
class RandomSource : public InputSource {
public:
    ///
    /// @brief Constructs the generator.
    ///
    /// @param[in] seed   The seed; the same seed and count produce the same inputs.
    /// @param[in] count  The number of inputs.
    /// @param[in] corpus Expressions to mutate; when empty, no mutation is generated.
    ///
    RandomSource(std::uint64_t seed, std::size_t count, std::vector<std::string> corpus = {});

    std::size_t size() const override { return count_; }
    std::optional<std::string> at(std::size_t index) const override;

private:
    std::uint64_t seed_;
    std::size_t count_;
    std::vector<std::string> corpus_;
};

///
/// @brief Loads every expression (valid and invalid) of corpus.json.
///
/// @param[in] path Path of the corpus file.
/// @return The expressions.
/// @throws std::runtime_error when the file cannot be read.
///
std::vector<std::string> load_corpus_expressions(const std::string& path);

///
/// @brief Records the outcomes of the reference and the candidate parsers on one reported input.
///
struct Difference
{
    std::size_t index; ///< Index of the input in its source.
    std::string input;
    ParseOutcome v1;
    ParseOutcome v2;
    std::string cause; ///< See difference_cause(); empty when the outcomes agree.
    Classification classification;
};

///
/// @brief Options of a differential run.
///
struct RunOptions
{
    std::size_t jobs         = 1;    ///< Number of concurrent child processes.
    std::size_t batch_size   = 2000; ///< Number of indices parsed by one child process.
    unsigned timeout_ms      = 5000; ///< Per-input, per-parser timeout.
    ParseFunction reference  = parse_with_v1;
    ParseFunction candidate  = parse_with_v2;
    std::string progress_tag = {};               ///< When non-empty, progress lines are written to std::cerr.
    bool silence_children    = true;             ///< Redirects the output of the parsers in the children to /dev/null.
    Classifier classifier    = classify_plainly; ///< Decides which inputs are reported and how they count.
    bool report_all          = false;            ///< Reports every input, including those classified Verdict::Agree.
};

///
/// @brief Summarises a differential run.
///
struct RunSummary
{
    std::size_t tested      = 0; ///< Inputs parsed (indices without input are not counted).
    std::size_t differences = 0;
    std::map<std::string, std::size_t> count_by_cause;
    std::map<std::string, Difference> shortest_by_cause; ///< The shortest differing input of each cause.
    std::size_t failures = 0; ///< Inputs classified Verdict::Unexplained or Verdict::MissingDeviation.
    std::map<std::string, std::size_t> count_by_label;   ///< Inputs not classified Verdict::Agree, by label.
    std::map<std::string, Difference> shortest_by_label; ///< The shortest input of each label.
};

///
/// @brief Compares the reference and candidate parsers on every input of @p source.
///
/// @details The indices are split into batches, each parsed in a forked child process; up to
/// RunOptions::jobs children run at once. A child reports its differences through a pipe and its
/// progress through shared memory. When a child is terminated by a signal or a timeout, the input in
/// progress is re-run alone, once per parser, each in its own child, to isolate the crash or the
/// timeout and attribute it to one parser; the batch then resumes after that input.
///
/// @param[in] source        The inputs.
/// @param[in] options       The run options.
/// @param[in] on_difference Called in the parent process for every reported input (every input not
///                          classified Verdict::Agree, or every input with RunOptions::report_all),
///                          in no particular order.
/// @return The summary of the run.
/// @throws std::runtime_error when a pipe, the shared memory or a child process cannot be created.
///
RunSummary run_differential(const InputSource& source,
                            const RunOptions& options,
                            const std::function<void(const Difference&)>& on_difference = {});

///
/// @brief Formats one difference as a TSV line (without the trailing newline).
///
/// @details The fields are: verdict, label, cause, index, input, then for V1 and V2 each: outcome, flat, bracketed,
/// structure and detail. Every field is escaped with escape().
///
/// @param[in] difference The difference.
/// @return The TSV line.
///
std::string to_tsv(const Difference& difference);

///
/// @brief Returns the header line of the TSV format of to_tsv() (without the trailing newline).
///
/// @return The header line.
///
std::string tsv_header();

///
/// @brief Formats one difference for a human reader, on several indented lines.
///
/// @param[in] difference The difference.
/// @return The text, ending with a newline.
///
std::string describe(const Difference& difference);

} // namespace ecf::test::expressions
