// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @file
/// @brief The tests of the test framework itself: UnitTest.hpp and UnitTestMain.hpp.
///
/// The suite Sample holds small test cases, many of which fail on purpose. Run without arguments, this program runs
/// itself again with the options of the runner, and compares the results with those expected. The comparisons do not
/// use the framework: a runner that accepts everything would otherwise accept its own defects.
///

#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

#include <sys/resource.h>

#include "ecflow/test/scaffold/Process.hpp"

///
/// @brief Leaves the function main() out of the runner: it is defined below.
///
#define ECF_TEST_NO_MAIN
#include "ecflow/test/scaffold/UnitTestMain.hpp"

namespace {

int evaluated = 0; ///< Number of calls to text_of()

///
/// @brief Returns a text, and counts the calls.
///
/// @return The text
///
std::string text_of() {
    ++evaluated;
    return "text";
}

///
/// @brief Returns whether the sample program was started with a given argument, after '--'.
///
/// @param[in] argument The argument
/// @return True when it is the first argument
///
bool was_given(const std::string& argument) {
    const auto& program = ecf::test::program();
    return program.argc > 1 && program.argv[1] == argument;
}

///
/// @brief Returns whether an exception has the text "seven".
///
/// @param[in] e The exception
/// @return True for that text
///
bool is_seven(const std::runtime_error& e) {
    return std::string{e.what()} == "seven";
}

///
/// @brief Records that it runs, then throws an exception accepted by is_seven().
///
/// @param[out] started Set to true
/// @throws std::runtime_error always
///
void start_and_throw_seven(bool& started) {
    started = true;
    throw std::runtime_error("seven");
}

///
/// @brief Builds a predicate that accepts the exceptions of is_seven(), provided that the statement has already run.
///
/// @param[in] started Whether the statement has run
/// @return The predicate
///
auto is_seven_once(bool started) {
    return [started](const std::runtime_error& e) { return started && is_seven(e); };
}

///
/// @brief Refuses to run a test case.
///
/// @return The answer, with a reason
///
ecf::test::Precondition refuse() {
    return {false, "it is refused"};
}

///
/// @brief Refuses to run a test case, without saying why.
///
/// @return The answer, without a reason
///
ecf::test::Precondition refuse_silently() {
    return {false, {}};
}

///
/// @brief Refuses to run a test case after a failed assertion.
///
/// @return The answer, with a reason
///
ecf::test::Precondition refuse_after_failure() {
    ECF_CHECKM(false, "failed in the precondition");
    return {false, "it is refused"};
}

///
/// @brief Calls itself until the stack is exhausted.
///
/// @param[in] depth Number of calls so far
/// @return A number that depends on every call, so that none of them is optimised away
///
int exhaust_stack(int depth) {
    volatile char block[4096];
    block[depth % 4096] = static_cast<char>(depth);
    return depth < 0 ? 0 : exhaust_stack(depth + 1) + block[depth % 4096];
}

///
/// @brief Accepts to run a test case.
///
/// @return The answer
///
ecf::test::Precondition accept() {
    return {};
}

///
/// @brief Fails to tell whether a test case can run.
///
/// @return Nothing
/// @throws std::runtime_error always
///
ecf::test::Precondition unable() {
    throw std::runtime_error("unable to tell");
}

///
/// @brief A global fixture that writes when it is set up and torn down, and fails when it is asked to.
///
struct SampleGlobalFixture
{
    ///
    /// @brief Writes a line; fails with the argument "fail_check", "fail_require", "throw_in_setup" or
    /// "abort_in_setup".
    ///
    void setup() {
        std::cout << "global setup" << std::endl;
        ECF_CHECK(!was_given("fail_check"));
        ECF_REQUIRE(!was_given("fail_require"));
        if (was_given("throw_in_setup")) {
            throw 1;
        }
        if (was_given("abort_in_setup")) {
            std::abort();
        }
    }

    ///
    /// @brief Writes a line; fails with the argument "throw_in_teardown".
    ///
    void teardown() {
        std::cout << "global teardown" << std::endl;
        if (was_given("throw_in_teardown")) {
            throw std::runtime_error("teardown");
        }
    }

    ///
    /// @brief Writes a line.
    ///
    ~SampleGlobalFixture() { std::cout << "global destruction" << std::endl; }
};

///
/// @brief A global fixture that only has the function setup().
///
struct SetupOnlyFixture
{
    ///
    /// @brief Writes a line.
    ///
    void setup() { std::cout << "only setup" << std::endl; }
};

///
/// @brief A global fixture that only has the function teardown().
///
struct TeardownOnlyFixture
{
    ///
    /// @brief Writes a line.
    ///
    void teardown() { std::cout << "only teardown" << std::endl; }
};

///
/// @brief The fixture of a suite.
///
struct SampleFixture
{
    int seven = 7; ///< Changed by a test case, to show that the next one has a new fixture
};

///
/// @brief The fixture of a single test case.
///
struct OtherFixture
{
    int eight = 8; ///< A value to check
};

} // namespace

ECF_TEST_GLOBAL_FIXTURE(TeardownOnlyFixture);
ECF_TEST_GLOBAL_FIXTURE(SampleGlobalFixture);
ECF_TEST_GLOBAL_FIXTURE(SetupOnlyFixture);

ECF_TEST_SUITE(Sample)

ECF_TEST_SUITE(Passes)

///
/// @brief Uses conditions that hold; the messages are not evaluated.
///
ECF_TEST_CASE(conditions) {
    evaluated = 0;
    ECF_CHECK(true);
    ECF_REQUIRE(1 == 1);
    ECF_CHECKM(true, {"a", text_of()});
    ECF_REQUIREM(true, text_of());
    ECF_REQUIREM(true, {"a", text_of()});
    ECF_WARNM(true, text_of());
    ECF_WARNM(true, {"a", text_of()});
    ECF_CHECK_EQUAL(evaluated, 0);
}

///
/// @brief Uses comparisons that hold.
///
ECF_TEST_CASE(comparisons) {
    ECF_CHECK_EQUAL(1, 1);
    ECF_CHECK_NE(1, 2);
    ECF_CHECK_LT(1, 2);
    ECF_CHECK_LE(1, 2);
    ECF_CHECK_LE(2, 2);
    ECF_CHECK_GT(3, 2);
    ECF_CHECK_GE(2, 1);
    ECF_CHECK_GE(2, 2);
    ECF_REQUIRE_EQUAL(std::string{"a"}, "a");
    ECF_REQUIRE_NE(1, 2);
    ECF_REQUIRE_LT(1, 2);
    ECF_REQUIRE_LE(1, 2);
    ECF_REQUIRE_LE(2, 2);
    ECF_REQUIRE_GT(2, 1);
    ECF_REQUIRE_GE(2, 1);
    ECF_REQUIRE_GE(2, 2);
}

///
/// @brief Compares equal C strings held at different addresses.
///
ECF_TEST_CASE(c_strings) {
    const char a[]  = "text";
    const char* b   = "text";
    const auto copy = std::string{"text"};
    ECF_CHECK_EQUAL(a, b);
    ECF_CHECK_EQUAL(copy.c_str(), a);
}

///
/// @brief Expects exceptions that are thrown, and none where there is none.
///
/// The predicate on an exception is evaluated after the statement.
///
ECF_TEST_CASE(exceptions) {
    ECF_CHECK_THROW(throw std::runtime_error("x"), std::exception);
    ECF_REQUIRE_THROW(throw 1, int);
    ECF_CHECK_EXCEPTION(throw std::runtime_error("seven"), std::runtime_error, is_seven);
    bool started = false;
    ECF_CHECK_EXCEPTION(start_and_throw_seven(started), std::runtime_error, is_seven_once(started));
    ECF_CHECK_NO_THROW(text_of());
    ECF_REQUIRE_NO_THROW(text_of());
}

///
/// @brief Compares equal sequences of different types, and close numbers.
///
ECF_TEST_CASE(collections_and_close_numbers) {
    const std::vector<int> a{1, 2};
    const std::set<int> b{1, 2};
    ECF_CHECK_EQUAL_COLLECTIONS(a.begin(), a.end(), b.begin(), b.end());
    ECF_CHECK_CLOSE(100.0, 100.5, 1.0);
    ECF_CHECK_CLOSE(0.0, 0.0, 1.0);
}

///
/// @brief Raises a warning, which is not a failure, and writes a message.
///
ECF_TEST_CASE(warning) {
    ECF_WARNM(false, "only a warning");
    ECF_WARNM(false, {"warning ", 2});
    ECF_TEST_MESSAGE("only " << "a message");
    ECF_CHECK(true);
}

///
/// @brief Makes assertions in several threads.
///
ECF_TEST_CASE(threads) {
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([] {
            for (int j = 0; j < 1000; ++j) {
                ECF_CHECK_EQUAL(j, j);
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
}

///
/// @brief Uses a described block as the only statement of a condition: the 'else' belongs to the condition.
///
ECF_TEST_CASE(context_in_condition) {
    bool otherwise = false;
    // Without braces around the described block, which would hide a missing 'else'
    // clang-format off
    if (was_given("nothing of the kind"))
        ECF_TEST_CONTEXT("described") {
            ECF_CHECK(false);
        }
    else {
        otherwise = true;
    }
    // clang-format on
    ECF_CHECK(otherwise);
}

///
/// @brief Makes no assertion.
///
ECF_TEST_CASE(nothing) {
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(Fails)

///
/// @brief Continues after a failed check.
///
ECF_TEST_CASE(check) {
    ECF_CHECK(false);
    ECF_CHECKM(false, {"number ", 1});
    ECF_CHECKM(false, std::string{"text without braces"});
    ECF_CHECKM(false, {std::string{"text in braces"}});
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement.
///
ECF_TEST_CASE(require) {
    ECF_CHECK(true);
    ECF_REQUIRE(false);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is different from another.
///
ECF_TEST_CASE(require_ne) {
    ECF_REQUIRE_NE(1, 1);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is less than another.
///
ECF_TEST_CASE(require_lt) {
    ECF_REQUIRE_LT(1, 1);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is less than another, with the values in the opposite order.
///
ECF_TEST_CASE(require_lt_reversed) {
    ECF_REQUIRE_LT(2, 1);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is not greater than another.
///
ECF_TEST_CASE(require_le) {
    ECF_REQUIRE_LE(2, 1);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is greater than another.
///
ECF_TEST_CASE(require_gt) {
    ECF_REQUIRE_GT(1, 1);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is greater than another, with the values in the opposite order.
///
ECF_TEST_CASE(require_gt_reversed) {
    ECF_REQUIRE_GT(1, 2);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement that a value is not less than another.
///
ECF_TEST_CASE(require_ge) {
    ECF_REQUIRE_GE(1, 2);
    ECF_CHECK(true);
}

///
/// @brief Ends at a failed requirement with a message.
///
ECF_TEST_CASE(require_message) {
    ECF_REQUIREM(false, {"number ", 2});
    ECF_CHECK(true);
}

///
/// @brief Ends at an unconditional failure.
///
ECF_TEST_CASE(fail) {
    ECF_FAIL("number " << 3);
}

///
/// @brief Uses comparisons that do not hold.
///
ECF_TEST_CASE(comparisons) {
    ECF_CHECK_EQUAL(1, 2);
    ECF_CHECK_NE(1, 1);
    ECF_CHECK_LT(2, 1);
    ECF_CHECK_LT(2, 2);
    ECF_CHECK_LE(3, 2);
    ECF_CHECK_GT(1, 2);
    ECF_CHECK_GT(2, 2);
    ECF_CHECK_GE(1, 2);
    ECF_REQUIRE_EQUAL(3, 4);
    ECF_CHECK(true);
}

///
/// @brief Compares different C strings, one of which is null.
///
ECF_TEST_CASE(c_strings) {
    const char* a    = "text";
    const char* b    = "other";
    const char* none = nullptr;
    ECF_CHECK_EQUAL(a, b);
    ECF_CHECK_EQUAL(none, b);
}

///
/// @brief Expects exceptions that are not thrown.
///
ECF_TEST_CASE(not_thrown) {
    ECF_CHECK_THROW(text_of(), std::exception);
    ECF_CHECK(true);
    ECF_REQUIRE_THROW(text_of(), std::exception);
    ECF_CHECK(true);
}

///
/// @brief Expects another type of exception: the one thrown ends the test case.
///
ECF_TEST_CASE(other_exception) {
    ECF_CHECK_THROW(throw std::logic_error("other"), std::runtime_error);
    ECF_CHECK(true);
}

///
/// @brief Expects an exception that its predicate refuses.
///
ECF_TEST_CASE(refused_exception) {
    ECF_CHECK_EXCEPTION(throw std::runtime_error("six"), std::runtime_error, is_seven);
    ECF_CHECK(true);
}

///
/// @brief Throws where nothing is expected to be thrown.
///
ECF_TEST_CASE(thrown) {
    ECF_CHECK_NO_THROW(throw 1);
    ECF_CHECK(true);
    ECF_REQUIRE_NO_THROW(throw 1);
    ECF_CHECK(true);
}

///
/// @brief Lets an exception escape.
///
ECF_TEST_CASE(escaped) {
    ECF_CHECK(true);
    throw std::runtime_error("the reason");
}

///
/// @brief Lets an exception escape from two described blocks.
///
ECF_TEST_CASE(escaped_from_context) {
    ECF_TEST_CONTEXT("left first") {
        ECF_CHECK(true);
    }
    ECF_TEST_CONTEXT("outer block") {
        ECF_TEST_CONTEXT("inner block") {
            throw std::runtime_error("from the blocks");
        }
    }
}

///
/// @brief Catches the exception that leaves a described block: the description is not that of the next failure.
///
ECF_TEST_CASE(caught_from_context) {
    try {
        ECF_TEST_CONTEXT("block left") {
            throw std::runtime_error("caught");
        }
    }
    catch (const std::runtime_error&) {
        ECF_CHECKM(false, "after the exception");
    }
    throw std::runtime_error("after the failure");
}

///
/// @brief Fails a requirement inside a described block, which is thus left by an exception.
///
ECF_TEST_CASE(require_in_context) {
    ECF_TEST_CONTEXT("block of the requirement") {
        ECF_REQUIREM(false, "required");
    }
}

///
/// @brief Lets an exception escape: the description left by the previous test case is not that of this exception.
///
ECF_TEST_CASE(escaped_after_context) {
    throw std::runtime_error("of the next test case");
}

///
/// @brief Lets an exception escape that does not derive from std::exception.
///
ECF_TEST_CASE(escaped_number) {
    throw 3;
}

///
/// @brief Fails a requirement where nothing is expected to be thrown: the requirement still ends the test case.
///
ECF_TEST_CASE(require_inside_no_throw) {
    ECF_CHECK_NO_THROW(ECF_REQUIRE(false));
    ECF_CHECK(true);
}

///
/// @brief Fails a requirement where an exception is expected: the requirement is not taken for that exception.
///
ECF_TEST_CASE(require_inside_throw) {
    ECF_CHECK_THROW(ECF_REQUIRE(false), std::exception);
    ECF_CHECK(true);
}

///
/// @brief Compares sequences that differ in a value and in size, and numbers that are not close.
///
ECF_TEST_CASE(collections_and_close_numbers) {
    const std::vector<int> a{1, 2, 3};
    const std::vector<int> b{1, 4};
    ECF_CHECK_EQUAL_COLLECTIONS(a.begin(), a.end(), b.begin(), b.end());
    ECF_CHECK_CLOSE(100.0, 102.0, 1.0);
    ECF_CHECK_CLOSE(1e308, 1.5e308, 2.0);
    ECF_CHECK_CLOSE(0.0, 1.0, 50.0);
}

///
/// @brief Compares numbers whose difference overflows, and infinite numbers: none of them are close.
///
ECF_TEST_CASE(close_infinite_numbers) {
#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
    // The compiler assumes that no result is infinite, by default for the Intel ones: the outcome is not defined
    ECF_CHECK(false);
    ECF_CHECK(false);
#else
    const double infinity = std::numeric_limits<double>::infinity();
    ECF_CHECK_CLOSE(1.5e308, -1.5e308, 150.0);
    ECF_CHECK_CLOSE(infinity, infinity, 1.0);
#endif
}

///
/// @brief Describes failures with the enclosing block, and one of them with a description of its own.
///
ECF_TEST_CASE(context) {
    ECF_TEST_CONTEXT("outer " << 1) {
        ECF_TEST_INFO("only the first");
        ECF_CHECKM(false, "first");
        ECF_CHECKM(false, "second");
    }
    ECF_CHECKM(false, "third");
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_WITH(Fixtures, SampleFixture)

///
/// @brief Uses, and changes, the fixture of the suite.
///
ECF_TEST_CASE(of_the_suite) {
    ECF_CHECK_EQUAL(seven, 7);
    seven = 0;
}

///
/// @brief Uses the fixture of the suite after another test case changed its own.
///
ECF_TEST_CASE(of_the_suite_again) {
    ECF_CHECK_EQUAL(seven, 7);
}

///
/// @brief Uses a fixture of its own.
///
ECF_TEST_CASE_WITH(of_the_case, OtherFixture) {
    ECF_CHECK_EQUAL(eight, 8);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE(Properties)

///
/// @brief Depends on a test case that fails.
///
ECF_TEST_CASE(after_failed, *ecf::test::depends_on("Sample/Fails/check")) {
    ECF_CHECK(true);
}

///
/// @brief Depends on a test case that is run only when selected.
///
ECF_TEST_CASE(after_disabled, *ecf::test::depends_on("Sample/Properties/passes_when_selected")) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected, also through the test case that depends on it.
///
ECF_TEST_CASE(passes_when_selected, *ecf::test::disabled()) {
    ECF_CHECK(true);
}

///
/// @brief Depends on a test case declared later, which passes.
///
ECF_TEST_CASE(after_passed, *ecf::test::depends_on("Sample/Properties/last")) {
    ECF_CHECK(true);
}

///
/// @brief Has a precondition that does not hold.
///
ECF_TEST_CASE(refused, *ecf::test::precondition(refuse)) {
    ECF_CHECK(true);
}

///
/// @brief Has a precondition that does not hold, and gives no reason.
///
ECF_TEST_CASE(refused_silently, *ecf::test::precondition(refuse_silently)) {
    ECF_CHECK(true);
}

///
/// @brief Has two preconditions, the first of which does not hold.
///
ECF_TEST_CASE(refused_first, *ecf::test::precondition(refuse) * ecf::test::precondition(accept)) {
    ECF_CHECK(true);
}

///
/// @brief Has two preconditions, the last of which does not hold.
///
ECF_TEST_CASE(refused_last, *ecf::test::precondition(accept) * ecf::test::precondition(refuse)) {
    ECF_CHECK(true);
}

///
/// @brief Has a precondition that fails, which is a failure of the test case.
///
ECF_TEST_CASE(unable_to_tell, *ecf::test::precondition(unable)) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected: has a precondition that does not hold, after a failed assertion.
///
ECF_TEST_CASE(refused_after_failure, *ecf::test::disabled() * ecf::test::precondition(refuse_after_failure)) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected: depends on itself.
///
ECF_TEST_CASE(cycle, *ecf::test::disabled() * ecf::test::depends_on("Sample/Properties/cycle")) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected: depends on a test case that depends on this one.
///
ECF_TEST_CASE(long_cycle, *ecf::test::disabled() * ecf::test::depends_on("Sample/Properties/long_cycle_end")) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected: closes the cycle of the previous test case.
///
ECF_TEST_CASE(long_cycle_end, *ecf::test::disabled() * ecf::test::depends_on("Sample/Properties/long_cycle")) {
    ECF_CHECK(true);
}

///
/// @brief Is run only when selected: ends the program with a fatal signal.
///
ECF_TEST_CASE(aborted, *ecf::test::disabled()) {
    std::cout << "just before the signal\n";
    std::abort();
}

///
/// @brief Is run only when selected: exhausts the stack, of 8 MiB at most, unless a sanitizer handles that signal.
///
ECF_TEST_CASE(stack_exhausted, *ecf::test::disabled()) {
    struct sigaction current{};
    ECF_REQUIRE_EQUAL(::sigaction(SIGSEGV, nullptr, &current), 0);
    // Without any handler, the signal ends the program with a status that is not the expected one
    if ((current.sa_flags & SA_SIGINFO) != 0 ||
        (current.sa_handler != SIG_DFL && current.sa_handler != &ecf::test::ecf_test_on_fatal_signal)) {
        std::cout << "the signal has another handler\n";
        return;
    }
    struct rlimit limit{};
    ECF_REQUIRE_EQUAL(::getrlimit(RLIMIT_STACK, &limit), 0);
    limit.rlim_cur = std::min<rlim_t>(limit.rlim_cur, 8 * 1024 * 1024);
    ECF_REQUIRE_EQUAL(::setrlimit(RLIMIT_STACK, &limit), 0);
    ECF_CHECK_EQUAL(exhaust_stack(0), 0);
}

///
/// @brief Is run only when selected: receives the argument given for the tests.
///
ECF_TEST_CASE(argument, *ecf::test::disabled()) {
    ECF_CHECK(was_given("--given=1") || was_given("given"));
}

///
/// @brief Passes, for the test case that depends on it.
///
ECF_TEST_CASE(last) {
    ECF_CHECK(true);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()

namespace {

int defects = 0; ///< Number of expectations that did not hold

// The expected exit codes, stated apart from those of the runner
constexpr int status_success = 0;   ///< Every test case has passed
constexpr int status_error   = 200; ///< The tests could not run
constexpr int status_failure = 201; ///< A test case has failed

///
/// @brief Records, without the framework, whether an expectation holds.
///
/// @param[in] holds Whether it holds
/// @param[in] what  Description of what is wrong when it does not
///
void expect(bool holds, const std::string& what) {
    if (!holds) {
        ++defects;
        std::cout << "DEFECT: " << what << std::endl;
    }
}

///
/// @brief What a run of the sample test cases left.
///
struct Run
{
    int status{0};                              ///< Exit status, as returned by Process::wait()
    std::string output;                         ///< Standard output, and standard error
    std::map<std::string, std::string> results; ///< For each path: outcome, and assertions passed, failed, and warnings
};

///
/// @brief Reads a file.
///
/// @param[in] file The file
/// @return The content; empty when the file does not exist
///
std::string content_of(const fs::path& file) {
    std::ifstream in{file};
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

///
/// @brief Runs the sample test cases in a process of their own.
///
/// @param[in] program   This program
/// @param[in] directory Directory for the files of the run
/// @param[in] arguments Arguments of the runner
/// @return The outcome
///
Run run_sample(const fs::path& program, const fs::path& directory, const std::vector<std::string>& arguments) {
    const auto results = directory / "results.tsv";
    const auto output  = directory / "output.log";
    fs::remove(results);
    fs::remove(output);

    std::vector<std::string> all{"--results=" + results.string()};
    all.insert(all.end(), arguments.begin(), arguments.end());

    Run run;
    ecf::test::scaffold::Process process{program, all, directory, output};
    run.status = process.wait();
    run.output = content_of(output);

    std::istringstream lines{content_of(results)};
    for (std::string line; std::getline(lines, line);) {
        const auto tab = line.find('\t');
        auto values    = line.substr(tab + 1);
        for (auto& c : values) {
            c = c == '\t' ? ' ' : c;
        }
        run.results[line.substr(0, tab)] = values;
    }
    return run;
}

///
/// @brief Returns the results expected from the sample test cases.
///
/// @return The results, in the form of Run::results
///
const std::map<std::string, std::string>& expected_results() {
    static const std::map<std::string, std::string> expected{
        {"Sample/Passes/conditions", "passed 8 0 0"},
        {"Sample/Passes/comparisons", "passed 16 0 0"},
        {"Sample/Passes/c_strings", "passed 2 0 0"},
        {"Sample/Passes/exceptions", "passed 6 0 0"},
        {"Sample/Passes/collections_and_close_numbers", "passed 3 0 0"},
        {"Sample/Passes/warning", "passed 1 0 2"},
        {"Sample/Passes/threads", "passed 4000 0 0"},
        {"Sample/Passes/context_in_condition", "passed 1 0 0"},
        {"Sample/Passes/nothing", "passed 0 0 0"},
        {"Sample/Fails/check", "failed 1 4 0"},
        {"Sample/Fails/require", "failed 1 1 0"},
        {"Sample/Fails/require_ne", "failed 0 1 0"},
        {"Sample/Fails/require_lt", "failed 0 1 0"},
        {"Sample/Fails/require_lt_reversed", "failed 0 1 0"},
        {"Sample/Fails/require_le", "failed 0 1 0"},
        {"Sample/Fails/require_gt", "failed 0 1 0"},
        {"Sample/Fails/require_gt_reversed", "failed 0 1 0"},
        {"Sample/Fails/require_ge", "failed 0 1 0"},
        {"Sample/Fails/require_message", "failed 0 1 0"},
        {"Sample/Fails/fail", "failed 0 1 0"},
        {"Sample/Fails/comparisons", "failed 0 9 0"},
        {"Sample/Fails/c_strings", "failed 0 2 0"},
        {"Sample/Fails/not_thrown", "failed 1 2 0"},
        {"Sample/Fails/other_exception", "failed 0 1 0"},
        {"Sample/Fails/refused_exception", "failed 1 1 0"},
        {"Sample/Fails/thrown", "failed 1 2 0"},
        {"Sample/Fails/escaped", "failed 1 1 0"},
        {"Sample/Fails/escaped_from_context", "failed 1 1 0"},
        {"Sample/Fails/caught_from_context", "failed 0 2 0"},
        {"Sample/Fails/require_in_context", "failed 0 1 0"},
        {"Sample/Fails/escaped_after_context", "failed 0 1 0"},
        {"Sample/Fails/escaped_number", "failed 0 1 0"},
        {"Sample/Fails/require_inside_no_throw", "failed 0 1 0"},
        {"Sample/Fails/require_inside_throw", "failed 0 1 0"},
        {"Sample/Fails/collections_and_close_numbers", "failed 0 4 0"},
        {"Sample/Fails/close_infinite_numbers", "failed 0 2 0"},
        {"Sample/Fails/context", "failed 0 3 0"},
        {"Sample/Fixtures/of_the_suite", "passed 1 0 0"},
        {"Sample/Fixtures/of_the_suite_again", "passed 1 0 0"},
        {"Sample/Fixtures/of_the_case", "passed 1 0 0"},
        {"Sample/Properties/after_failed", "skipped 0 0 0"},
        {"Sample/Properties/after_disabled", "skipped 0 0 0"},
        {"Sample/Properties/after_passed", "passed 1 0 0"},
        {"Sample/Properties/refused", "skipped 0 0 0"},
        {"Sample/Properties/refused_silently", "skipped 0 0 0"},
        {"Sample/Properties/refused_first", "skipped 0 0 0"},
        {"Sample/Properties/refused_last", "skipped 0 0 0"},
        {"Sample/Properties/unable_to_tell", "failed 0 1 0"},
        {"Sample/Properties/last", "passed 1 0 0"},
    };
    return expected;
}

///
/// @brief Checks the results of each test case against those expected.
///
/// @param[in] run  The run
/// @param[in] what Description of the run
///
void expect_all_results(const Run& run, const std::string& what) {
    for (const auto& [path, values] : expected_results()) {
        const auto found  = run.results.find(path);
        const auto actual = found == run.results.end() ? std::string{"nothing"} : found->second;
        expect(actual == values, what + ": " + path + " expected " + values + ", found " + actual);
    }
    expect(run.results.size() == expected_results().size(),
           what + ": the number of test cases run is " + std::to_string(run.results.size()));
}

///
/// @brief Checks that the output of a run holds a text.
///
/// @param[in] run  The run
/// @param[in] text The text
///
void expect_output(const Run& run, const std::string& text) {
    expect(run.output.find(text) != std::string::npos, "the output does not hold: " + text);
}

///
/// @brief Checks that the output of a run does not hold a text.
///
/// @param[in] run  The run
/// @param[in] text The text
///
void expect_no_output(const Run& run, const std::string& text) {
    expect(run.output.find(text) == std::string::npos, "the output holds: " + text);
}

///
/// @brief Checks the results, the status and the output of a run of every test case.
///
/// @param[in] program   This program
/// @param[in] directory Directory for the files of the runs
///
void check_complete_run(const fs::path& program, const fs::path& directory) {
    const auto all = run_sample(program, directory, {});
    expect(all.status == status_failure, "a run with failures ends with " + std::to_string(all.status));
    expect_all_results(all, "order of declaration");
    for (const auto text : {
             "global setup\nonly setup\n * Sample / Passes / conditions\n",
             "global teardown\nglobal destruction\nonly teardown\n",
             "Test case Sample/Passes/nothing did not check any assertions\n",
             "error: in \"Sample/Fails/check\": check false has failed\n",
             "error: in \"Sample/Fails/check\": number 1\n",
             "error: in \"Sample/Fails/check\": text without braces\n",
             "error: in \"Sample/Fails/check\": text in braces\n",
             "error: in \"Sample/Fails/require\": critical check false has failed\n",
             "error: in \"Sample/Fails/require_message\": number 2\n",
             "error: in \"Sample/Fails/fail\": number 3\n",
             "error: in \"Sample/Fails/comparisons\": check 1 == 2 has failed [1 != 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 1 != 1 has failed [1 == 1]\n",
             "error: in \"Sample/Fails/comparisons\": check 2 < 1 has failed [2 >= 1]\n",
             "error: in \"Sample/Fails/comparisons\": check 2 < 2 has failed [2 >= 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 3 <= 2 has failed [3 > 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 1 > 2 has failed [1 <= 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 2 > 2 has failed [2 <= 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 1 >= 2 has failed [1 < 2]\n",
             "error: in \"Sample/Fails/comparisons\": check 3 == 4 has failed [3 != 4]\n",
             "error: in \"Sample/Fails/require_ne\": check 1 != 1 has failed [1 == 1]\n",
             "error: in \"Sample/Fails/require_lt\": check 1 < 1 has failed [1 >= 1]\n",
             "error: in \"Sample/Fails/require_lt_reversed\": check 2 < 1 has failed [2 >= 1]\n",
             "error: in \"Sample/Fails/require_le\": check 2 <= 1 has failed [2 > 1]\n",
             "error: in \"Sample/Fails/require_gt\": check 1 > 1 has failed [1 <= 1]\n",
             "error: in \"Sample/Fails/require_gt_reversed\": check 1 > 2 has failed [1 <= 2]\n",
             "error: in \"Sample/Fails/require_ge\": check 1 >= 2 has failed [1 < 2]\n",
             "check a == b has failed [text != other]\n",
             "check none == b has failed [null string != other]\n",
             "exception std::exception expected but not raised\n",
             "incorrect exception std::runtime_error is caught\n",
             ": the reason\n",
             ": from the blocks\n    outer block\n    inner block\n",
             "unexpected exception of unknown type\n",
             "mismatch at position 1: [2 != 4]\n  collections size mismatch: [3 != 2]\n",
             "first\n    outer 1\n    only the first\n",
             "second\n    outer 1\n",
             "Sample/Properties/after_failed is skipped, because the test case Sample/Fails/check did not pass\n",
             "Sample/Properties/refused is skipped, because it is refused\n",
             "Sample/Properties/refused_silently is skipped, because its precondition does not hold\n",
             "failed: Sample/Fails/check\n",
         }) {
        expect_output(all, text);
    }
    expect_no_output(all, "second\n    outer 1\n    only the first");
    expect_no_output(all, "third\n    outer 1");
    expect_no_output(all, "block left");
    expect_output(all, "required\n    block of the requirement\n");
    expect_no_output(all, "of the next test case\n    block of the requirement");
    expect_no_output(all, "only a warning");
    expect_no_output(all, "only a message");

    // The order does not change the results; the seed 1 would stand for the time
    for (const std::string order : {"--random=2", "--random=3"}) {
        const auto shuffled = run_sample(program, directory, {order});
        expect(shuffled.status == status_failure, order + " ends with " + std::to_string(shuffled.status));
        expect_all_results(shuffled, order);
    }
}

///
/// @brief Checks the selection of test cases, their list, and the arguments given to them.
///
/// @param[in] program   This program
/// @param[in] directory Directory for the files of the runs
///
void check_selections(const fs::path& program, const fs::path& directory) {
    const auto suite = run_sample(program, directory, {"--run_test=Sample/Passes", "--log_level=message"});
    expect(suite.status == status_success, "a run without failures ends with " + std::to_string(suite.status));
    expect(suite.results.size() == 9, "the selection of a suite does not run exactly its test cases");
    expect_output(suite, "only a warning\n");
    expect_output(suite, "warning 2\n");
    expect_output(suite, "only a message\n");

    const auto some = run_sample(program, directory, {"-t", "Sample/Passes/c_*,warning:Sample/Fixtures/of_the_case"});
    expect(some.status == status_success && some.results.size() == 3,
           "a selection by patterns does not run what it names");

    const auto dependent = run_sample(program, directory, {"--run_test=Sample/Properties/after_passed"});
    expect(dependent.status == status_success && dependent.results.size() == 2,
           "the selection of a test case does not add the one it depends on");

    const auto enabling = run_sample(program, directory, {"--run_test=Sample/Properties/after_disabled"});
    expect(enabling.status == status_success && enabling.results.size() == 2,
           "the selection of a test case does not enable the one it depends on");

    const auto list = run_sample(program, directory, {"--list_content"});
    expect(list.status == status_success, "the list of the test cases ends with " + std::to_string(list.status));
    expect_output(list, "Sample/Passes/conditions*\n");
    expect_output(list, "Sample/Properties/aborted\n");

    const auto given = run_sample(program, directory, {"--run_test=Sample/Properties/argument", "--", "--given=1"});
    expect(given.status == status_success && given.results.size() == 1,
           "an argument after '--' does not reach the tests");

    const auto plain = run_sample(program, directory, {"given", "--run_test=Sample/Properties/argument"});
    expect(plain.status == status_success && plain.results.size() == 1, "a plain argument does not reach the tests");
}

///
/// @brief Checks the runs that fail outside the assertions of a test case.
///
/// @param[in] program   This program
/// @param[in] directory Directory for the files of the runs
///
void check_other_failures(const fs::path& program, const fs::path& directory) {
    for (const std::string wrong : {"--run_test=Sample/Unknown",
                                    "--unknown",
                                    "--log_level=unknown",
                                    "--random=12abc",
                                    "--random=-1",
                                    "--random=4294967296",
                                    "--results=",
                                    "-t",
                                    "--run_test=Sample/Properties/cycle",
                                    "--run_test=Sample/Properties/long_cycle"}) {
        const auto run = run_sample(program, directory, {wrong});
        expect(run.status == status_error, wrong + " ends with " + std::to_string(run.status));
    }

    const auto checked = run_sample(program, directory, {"--run_test=Sample/Passes", "--", "fail_check"});
    expect(checked.status == status_failure, "a failed global fixture ends with " + std::to_string(checked.status));

    for (const std::string how : {"fail_require", "throw_in_setup"}) {
        auto run = run_sample(program, directory, {"--run_test=Sample/Passes", "--", how});
        expect(run.status == status_failure, how + " ends with " + std::to_string(run.status));
        expect(run.results["Sample/Passes/conditions"] == "not_run 0 0 0", how + " does not leave the results");
        expect_no_output(run, " * Sample");
        expect_no_output(run, "only setup");
        expect_output(run, "global teardown\nglobal destruction\nonly teardown\n");
    }

    const auto crashed = run_sample(program, directory, {"--run_test=Sample/Passes", "--", "abort_in_setup"});
    expect(crashed.status == status_failure, "abort() in a fixture ends with " + std::to_string(crashed.status));
    expect_output(crashed, " in \"global fixture\"\n");

    const auto torn = run_sample(program, directory, {"--run_test=Sample/Passes", "--", "throw_in_teardown"});
    expect(torn.status == status_failure, "a failed teardown ends with " + std::to_string(torn.status));
    expect_output(torn, ": teardown\nglobal destruction\nonly teardown\n");

    const auto unwritten = run_sample(
        program, directory, {"--run_test=Sample/Passes", "--results=" + (directory / "missing" / "file").string()});
    expect(unwritten.status == status_error, "unwritten results end with " + std::to_string(unwritten.status));

    auto refused = run_sample(program, directory, {"--run_test=Sample/Properties/refused_after_failure"});
    expect(refused.status == status_failure,
           "a failed assertion of a precondition ends with " + std::to_string(refused.status));
    expect(refused.results["Sample/Properties/refused_after_failure"] == "failed 0 1 0",
           "a failed assertion of a precondition is not a failure of the test case");

    const auto exhausted = run_sample(program, directory, {"--run_test=Sample/Properties/stack_exhausted"});
    if (exhausted.output.find("the signal has another handler") != std::string::npos) {
        expect(exhausted.status == status_success,
               "a signal with another handler ends with " + std::to_string(exhausted.status));
    }
    else {
        expect(exhausted.status == status_failure, "an exhausted stack ends with " + std::to_string(exhausted.status));
        expect_output(exhausted, " in \"Sample/Properties/stack_exhausted\"\n");
    }

    const auto aborted = run_sample(program, directory, {"--run_test=Sample/Properties/aborted"});
    expect(aborted.status == status_failure, "abort() ends with " + std::to_string(aborted.status));
    expect_output(aborted, "just before the signal\n");
    expect_output(aborted, "fatal signal " + std::to_string(SIGABRT) + " in \"Sample/Properties/aborted\"\n");
}

} // namespace

///
/// @brief Runs the sample test cases when there are arguments; otherwise, checks the runner with them.
///
/// @param[in] argc The number of arguments
/// @param[in] argv The arguments, those of the runner
/// @return The status of the runner when there are arguments; otherwise 0 when it works as expected, and 1 when it does
///         not
///
int main(int argc, char* argv[]) {
    if (argc > 1) {
        return ecf::test::run_tests(argc, argv);
    }

    // A new directory: one left by another run is never reused, nor removed
    auto name = (fs::current_path() / "u_core_unit_test.XXXXXX").string();
    if (!::mkdtemp(name.data())) {
        std::cout << "The directory " << name << " cannot be created" << std::endl;
        return 1;
    }
    const fs::path directory{name};
    try {
        const auto program = fs::absolute(argv[0]);
        check_complete_run(program, directory);
        check_selections(program, directory);
        check_other_failures(program, directory);
    }
    catch (const std::exception& e) {
        expect(false, e.what());
    }
    std::error_code ignored;
    fs::remove_all(directory, ignored);

    std::cout << (defects == 0 ? "The runner works as expected" : "The runner does not work as expected") << std::endl;
    return defects == 0 ? 0 : 1;
}
