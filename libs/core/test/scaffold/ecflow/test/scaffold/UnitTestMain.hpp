// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// @file
/// @brief The runner of the C++ tests of ecFlow. Included by exactly one source of each test program.
///
/// The macro ECF_TEST_NO_MAIN, defined before the inclusion, leaves out the function main(): the program then calls
/// ecf::test::run_tests() itself.
///
/// A fatal signal, such as the one of abort(), names the test case and ends the program at once with exit_failure: the
/// other test cases do not run, the global fixtures are not torn down, and the results are not written.
///

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <typeinfo>
#include <unistd.h>

#include "ecflow/test/scaffold/UnitTest.hpp"

namespace ecf::test {

inline constexpr int exit_success = 0;   ///< Every test case selected has passed, or was skipped
inline constexpr int exit_error   = 200; ///< The tests could not run: wrong option, or no test case
inline constexpr int exit_failure = 201; ///< A test case or a global fixture has failed, or a fatal signal was received

///
/// @brief The command line of a test program.
///
struct Options
{
    std::vector<std::string> filters; ///< Selections of test cases; empty for all those not disabled
    std::string results;              ///< File that receives the results of each test case; empty for none
    bool list{false};                 ///< Whether to list the test cases, instead of running them
    bool help{false};                 ///< Whether to describe the options, instead of running the tests
    bool random{false};               ///< Whether to run the test cases in a random order
    unsigned seed{0};                 ///< Seed of the random order
};

///
/// @brief Returns whether a name matches a pattern.
///
/// @param[in] pattern The pattern, in which '*' stands for any text, possibly empty
/// @param[in] name    The name
/// @return True when the whole name matches
///
inline bool matches_pattern(const char* pattern, const char* name) {
    if (*pattern == '\0') {
        return *name == '\0';
    }
    if (*pattern == '*') {
        return matches_pattern(pattern + 1, name) || (*name != '\0' && matches_pattern(pattern, name + 1));
    }
    return *pattern == *name && matches_pattern(pattern + 1, name + 1);
}

///
/// @brief Splits a text.
///
/// @param[in] text      The text
/// @param[in] separator The separator
/// @return The parts between the separators, including the empty ones
///
inline std::vector<std::string> split_text(const std::string& text, char separator) {
    std::vector<std::string> parts{""};
    for (const char c : text) {
        if (c == separator) {
            parts.emplace_back();
        }
        else {
            parts.back() += c;
        }
    }
    return parts;
}

///
/// @brief Returns whether a selection includes a test case.
///
/// @param[in] filter Names separated by '/', from the outermost suite; each is a list of patterns separated by ','.
///                   A selection that ends at a suite includes everything in it.
/// @param[in] path   Full path of the test case
/// @return True when the test case is selected
///
inline bool is_selected(const std::string& filter, const std::string& path) {
    const auto wanted = split_text(filter, '/');
    const auto names  = split_text(path, '/');
    if (wanted.size() > names.size()) {
        return false;
    }
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const auto patterns = split_text(wanted[i], ',');
        if (std::none_of(patterns.begin(), patterns.end(), [&](const std::string& pattern) {
                return matches_pattern(pattern.c_str(), names[i].c_str());
            })) {
            return false;
        }
    }
    return true;
}

///
/// @brief Reads the seed of the random order.
///
/// @param[in] value Decimal digits; none, or the number 1, for a seed taken from the time
/// @return The seed; 0 to keep the order of declaration
/// @throws std::invalid_argument if the value is not a number
/// @throws std::out_of_range if the number is too large
///
inline unsigned parse_seed(const std::string& value) {
    if (value.find_first_not_of("0123456789") != std::string::npos) {
        throw std::invalid_argument("invalid seed " + value);
    }
    const auto seed = value.empty() ? 1 : std::stoul(value);
    if (seed > std::numeric_limits<unsigned>::max()) {
        throw std::out_of_range("the seed is too large: " + value);
    }
    return static_cast<unsigned>(seed == 1 ? std::time(nullptr) : seed);
}

///
/// @brief Reads the command line, and records in the state of the program the arguments that are for the tests.
///
/// These are the arguments given after '--', and any other that does not start with '-'.
///
/// @param[in] argc The number of arguments
/// @param[in] argv The arguments
/// @return The options
/// @throws std::invalid_argument if an option, or its value, is not known
///
inline Options parse_options(int argc, char* argv[]) {
    Options options;
    auto& arguments = program().argv;
    arguments.push_back(argv[0]);
    int i = 1;
    for (; i < argc && std::strcmp(argv[i], "--") != 0; ++i) {
        const std::string argument = argv[i];
        const auto equal           = argument.find('=');
        const auto name            = argument.substr(0, equal);
        std::string value          = equal == std::string::npos ? "" : argument.substr(equal + 1);
        if (name == "--run_test" || name == "-t") {
            if (equal == std::string::npos && i + 1 < argc && std::strcmp(argv[i + 1], "--") != 0) {
                value = argv[++i];
            }
            for (auto& filter : split_text(value, ':')) {
                options.filters.push_back(std::move(filter));
            }
        }
        else if (name == "--list_content") {
            options.list = true;
        }
        else if (name == "--random") {
            options.seed   = parse_seed(value);
            options.random = options.seed != 0;
        }
        else if (name == "--log_level") {
            // The levels of Boost.Test that include the messages or the warnings are accepted as well
            program().messages = value == "message" || value == "all" || value == "test_suite" || value == "warning";
            if (!program().messages && value != "error") {
                throw std::invalid_argument("unknown level " + argument);
            }
        }
        else if (name == "--results") {
            if (value.empty()) {
                throw std::invalid_argument("missing file in " + argument);
            }
            options.results = value;
        }
        else if (name == "--help") {
            options.help = true;
        }
        else if (argument.empty() || argument[0] != '-') {
            arguments.push_back(argv[i]);
        }
        else {
            throw std::invalid_argument("unknown option " + argument);
        }
    }
    for (++i; i < argc; ++i) {
        arguments.push_back(argv[i]);
    }
    program().argc = static_cast<int>(arguments.size());
    arguments.push_back(nullptr);
    return options;
}

///
/// @brief Returns the test case with a given path.
///
/// @param[in] path Full path of the test case
/// @return The test case
/// @throws std::invalid_argument if there is none
///
inline TestCase& find_case(const std::string& path) {
    const auto& cases = program().cases;
    const auto found  = std::find_if(cases.begin(), cases.end(), [&](const TestCase* c) { return c->path == path; });
    if (found == cases.end()) {
        throw std::invalid_argument("unknown test case " + path);
    }
    return **found;
}

///
/// @brief Adds a test case to those to run, after the test cases it depends on.
///
/// @param[in]     test     The test case
/// @param[in,out] selected The test cases to run, in order
/// @param[in,out] pending  The test cases being added, each of which depends on the next one
/// @param[in]     explicitly Whether the test cases to run were named: otherwise, those disabled are left out
/// @throws std::invalid_argument if the test case depends on itself, directly or not
///
inline void
select_case(TestCase& test, std::vector<TestCase*>& selected, std::vector<TestCase*>& pending, bool explicitly) {
    if ((test.decorators.disabled && !explicitly) ||
        std::find(selected.begin(), selected.end(), &test) != selected.end()) {
        return;
    }
    if (std::find(pending.begin(), pending.end(), &test) != pending.end()) {
        throw std::invalid_argument("the test case " + test.path + " depends on itself");
    }
    pending.push_back(&test);
    for (const auto& dependency : test.decorators.dependencies) {
        select_case(find_case(dependency), selected, pending, explicitly);
    }
    pending.pop_back();
    selected.push_back(&test);
}

///
/// @brief Returns the test cases to run, in order.
///
/// @param[in] options The options
/// @return The test cases selected, each after those it depends on
///
inline std::vector<TestCase*> select_cases(const Options& options) {
    auto cases = program().cases;
    if (options.random) {
        std::cout << "Test cases are run in a random order, with --random=" << options.seed << std::endl;
        std::shuffle(cases.begin(), cases.end(), std::mt19937{options.seed});
    }
    std::vector<TestCase*> selected;
    std::vector<TestCase*> pending;
    for (auto test : cases) {
        const auto& filters = options.filters;
        const bool wanted   = filters.empty() || std::any_of(filters.begin(), filters.end(), [&](const auto& f) {
                                return is_selected(f, test->path);
                            });
        if (wanted) {
            select_case(*test, selected, pending, !filters.empty());
        }
    }
    return selected;
}

///
/// @brief Returns whether a test case can run, after those it depends on.
///
/// @param[in] test The test case
/// @return The answer, always with a reason when the test case has to be skipped
///
inline Precondition can_run(const TestCase& test) {
    for (const auto& dependency : test.decorators.dependencies) {
        if (find_case(dependency).outcome != Outcome::passed) {
            return {false, "the test case " + dependency + " did not pass"};
        }
    }
    for (const auto precondition : test.decorators.preconditions) {
        if (const auto answer = precondition(); !answer.satisfied) {
            return {false, answer.reason.empty() ? "its precondition does not hold" : answer.reason};
        }
    }
    return {};
}

///
/// @brief Attaches to the next report the descriptions of the blocks left by the exception that is being handled.
///
inline void describe_exception() {
    auto& all = context();
    all.next.insert(all.next.begin(), all.left.begin(), all.left.end());
}

///
/// @brief The name written with a fatal signal: the path of the test case being run, or "global fixture".
///
/// Kept apart from the state of the program, as a signal handler can only read a lock-free atomic.
///
inline std::atomic<const char*> name_for_signals{"global fixture"};

///
/// @brief Records the test case being run.
///
/// @param[in] test The test case; null when it ends
///
inline void set_current(TestCase* test) {
    program().current = test;
    name_for_signals  = test ? test->path.c_str() : "global fixture";
}

///
/// @brief Calls a function of the tests, and reports an exception that leaves it as a failure.
///
/// The descriptions that the function leaves behind are discarded, so that they never describe what runs next.
///
/// @tparam F Type of the function
/// @param[in] function The function, without parameters
/// @param[in] file     Source file named in the report
/// @param[in] line     Line named in the report
/// @return True when no exception left the function
///
template <typename F>
bool run_guarded(const F& function, const char* file, int line) {
    bool completed = false;
    try {
        function();
        completed = true;
    }
    catch (const Abort&) {
        // Already reported
    }
    catch (const std::exception& e) {
        describe_exception();
        fail(Severity::check, file, line, std::string{"unexpected "} + typeid(e).name() + ": " + e.what());
    }
    catch (...) {
        describe_exception();
        fail(Severity::check, file, line, "unexpected exception of unknown type");
    }
    context().next.clear();
    context().left.clear();
    return completed;
}

///
/// @brief Names a test case and runs it, unless it has to be skipped, and records its outcome.
///
/// @param[in,out] test The test case
///
inline void run_case(TestCase& test) {
    set_current(&test);
    Precondition answer;
    if (!run_guarded([&] { answer = can_run(test); }, test.file, test.line)) {
        set_current(nullptr);
        test.outcome = Outcome::failed;
        return;
    }
    if (!answer.satisfied) {
        set_current(nullptr);
        // An assertion of the precondition can have failed
        test.outcome = test.failed == 0 ? Outcome::skipped : Outcome::failed;
        std::cout << "Test case " << test.path << " is skipped, because " << answer.reason << std::endl;
        return;
    }
    std::cout << " * ";
    for (const char c : test.path) {
        if (c == '/') {
            std::cout << " / ";
        }
        else {
            std::cout << c;
        }
    }
    std::cout << std::endl;

    run_guarded(test.run, test.file, test.line);
    set_current(nullptr);
    test.outcome = test.failed == 0 ? Outcome::passed : Outcome::failed;
    if (test.passed + test.failed + test.warned == 0) {
        std::cout << "Test case " << test.path << " did not check any assertions" << std::endl;
    }
}

///
/// @brief Writes the results of each test case, one per line: path, outcome, assertions passed, failed, and warnings.
///
/// @param[in] file  The file, replaced when it exists
/// @param[in] cases The test cases
/// @throws std::runtime_error if the file cannot be written
///
inline void write_results(const std::string& file, const std::vector<TestCase*>& cases) {
    std::ofstream out{file};
    for (const auto test : cases) {
        const char* outcome = test->outcome == Outcome::passed    ? "passed"
                              : test->outcome == Outcome::failed  ? "failed"
                              : test->outcome == Outcome::skipped ? "skipped"
                                                                  : "not_run";
        out << test->path << '\t' << outcome << '\t' << test->passed << '\t' << test->failed << '\t' << test->warned
            << '\n';
    }
    out.close();
    if (!out) {
        throw std::runtime_error("the results cannot be written to " + file);
    }
}

// Not inline: the other sources of the program only see the declaration
void fail(Severity severity, const char* file, int line, const std::string& text) {
    auto test = program().current.load();
    if (test) {
        ++(severity == Severity::warn ? test->warned : test->failed);
    }
    else if (severity != Severity::warn) {
        ++program().failed;
    }
    if (severity != Severity::warn || program().messages) {
        const std::lock_guard<std::mutex> lock{program().output};
        std::cout << file << ':' << line << ": " << (severity == Severity::warn ? "warning" : "error") << ": in \""
                  << (test ? test->path : "global fixture") << "\": " << text;
        for (const auto& scope : context().scopes) {
            std::cout << "\n    " << scope;
        }
        for (const auto& next : context().next) {
            std::cout << "\n    " << next;
        }
        std::cout << std::endl;
    }
    context().next.clear();
    context().left.clear();
    if (severity == Severity::require) {
        throw Abort{};
    }
}

///
/// @brief Names the test case that receives a fatal signal, and ends the program with exit_failure.
///
/// @param[in] signal The signal
///
extern "C" inline void ecf_test_on_fatal_signal(int signal) {
    // Only async-signal-safe calls
    const auto write_text = [](const char* text) {
        [[maybe_unused]] const auto written = ::write(STDERR_FILENO, text, std::strlen(text));
    };
    const char number[] = {static_cast<char>('0' + signal / 10), static_cast<char>('0' + signal % 10), '\0'};
    write_text("\nfatal signal ");
    write_text(signal < 10 ? number + 1 : number);
    write_text(" in \"");
    write_text(name_for_signals);
    write_text("\"\n");
    ::_exit(exit_failure);
}

///
/// @brief Has the fatal signals reported by ecf_test_on_fatal_signal().
///
/// The handler has a stack of its own in the main thread, so that it also runs when the stack of that thread is
/// exhausted.
///
inline void report_fatal_signals() {
    static char handler_stack[64 * 1024];
    stack_t stack{};
    if (::sigaltstack(nullptr, &stack) == 0 && (stack.ss_flags & SS_DISABLE) != 0) {
        stack          = stack_t{};
        stack.ss_sp    = handler_stack;
        stack.ss_size  = sizeof(handler_stack);
        stack.ss_flags = 0;
        ::sigaltstack(&stack, nullptr);
    }
    struct sigaction action{};
    action.sa_handler = &ecf_test_on_fatal_signal;
    action.sa_flags   = SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    sigaddset(&action.sa_mask, SIGPIPE); // The report can fail, and the exit code is still the one of a failure
    for (const int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) {
        // A handler already installed, for example by a sanitizer, is kept
        struct sigaction current{};
        if (::sigaction(signal, nullptr, &current) == 0 && (current.sa_flags & SA_SIGINFO) == 0 &&
            current.sa_handler == SIG_DFL) {
            ::sigaction(signal, &action, nullptr);
        }
    }
}

///
/// @brief Runs test cases.
///
/// @param[in] cases The test cases, in order
/// @return True when every test case has passed, or was skipped
///
inline bool run_cases(const std::vector<TestCase*>& cases) {
    std::size_t passed  = 0;
    std::size_t failed  = 0;
    std::size_t skipped = 0;
    std::size_t checks  = 0;
    std::vector<const TestCase*> failures;
    for (const auto test : cases) {
        run_case(*test);
        passed += test->outcome == Outcome::passed ? 1 : 0;
        skipped += test->outcome == Outcome::skipped ? 1 : 0;
        failed += test->failed;
        checks += test->passed + test->failed;
        if (test->outcome == Outcome::failed) {
            failures.push_back(test);
        }
    }

    for (const auto test : failures) {
        std::cout << "failed: " << test->path << '\n';
    }
    std::cout << "\n*** " << cases.size() << " test cases: " << passed << " passed, " << failures.size() << " failed, "
              << skipped << " skipped; " << checks << " assertions: " << failed << " failed" << std::endl;
    return failures.empty();
}

///
/// @brief Runs test cases between the setup and the teardown of the global fixtures.
///
/// Every fixture created is torn down and destroyed, in the reverse order, also when one could not be set up.
///
/// @param[in] cases The test cases, in order
/// @return exit_success, or exit_failure, also when a fixture could not be set up: the test cases do not run then
///
inline int run_with_fixtures(const std::vector<TestCase*>& cases) {
    report_fatal_signals();
    const auto& fixtures = program().fixtures;
    std::vector<void*> created;
    bool ready = true;
    for (std::size_t i = 0; ready && i < fixtures.size(); ++i) {
        const auto set_up = [&] {
            created.push_back(nullptr);
            created.back() = fixtures[i].create();
            fixtures[i].setup(created.back());
        };
        ready = run_guarded(set_up, fixtures[i].file, fixtures[i].line);
    }
    const bool success = ready && run_cases(cases);
    for (std::size_t i = created.size(); i-- > 0;) {
        if (created[i]) {
            run_guarded([&] { fixtures[i].teardown(created[i]); }, fixtures[i].file, fixtures[i].line);
            run_guarded([&] { fixtures[i].destroy(created[i]); }, fixtures[i].file, fixtures[i].line);
        }
    }
    if (!ready) {
        std::cout << "*** The test cases were not run: a global fixture could not be set up" << std::endl;
        return exit_failure;
    }
    if (program().failed > 0) {
        std::cout << "*** " << program().failed << " assertions failed outside any test case" << std::endl;
    }
    return success && program().failed == 0 ? exit_success : exit_failure;
}

///
/// @brief Runs the tests of the program, according to its command line.
///
/// @param[in] argc The number of arguments
/// @param[in] argv The arguments
/// @return exit_success, exit_failure or exit_error
///
inline int run_tests(int argc, char* argv[]) {
    // Each line is written at once, also to a file, so that a fatal signal does not lose those that explain it
    std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
    try {
        const auto options = parse_options(argc, argv);
        if (options.help) {
            std::cout
                << "Options:\n"
                   "  --run_test=<selection>, -t <selection>\n"
                   "      run only the selected test cases: <suite>/<case>, or <suite> for all those in it;\n"
                   "      '*' stands for any text, ',' separates names, and ':' separates selections\n"
                   "  --list_content\n"
                   "      list the test cases; '*' marks those run by default\n"
                   "  --random[=<seed>]\n"
                   "      run in a random order; without a seed, or with 1, the seed is the time; 0 keeps the order\n"
                   "  --log_level=message\n"
                   "      also write the messages and the warnings, as 'all', 'test_suite' and 'warning' do;\n"
                   "      'error' is the default\n"
                   "  --results=<file>\n"
                   "      write the results of each test case\n"
                   "  <argument>, -- <arguments>\n"
                   "      arguments for the tests; those that start with '-' are given after '--'\n";
            return exit_success;
        }
        if (options.list) {
            for (const auto test : program().cases) {
                std::cout << test->path << (test->decorators.disabled ? "" : "*") << '\n';
            }
            return exit_success;
        }

        const auto cases = select_cases(options);
        if (cases.empty()) {
            std::cerr << "Test setup error: no test case is selected" << std::endl;
            return exit_error;
        }

        const auto status = run_with_fixtures(cases);
        if (!options.results.empty()) {
            write_results(options.results, cases);
        }
        return status;
    }
    catch (const std::exception& e) {
        std::cerr << "Test setup error: " << e.what() << std::endl;
    }
    return exit_error;
}

} // namespace ecf::test

#if !defined(ECF_TEST_NO_MAIN)
///
/// @brief Runs the tests of the program.
///
/// @param[in] argc The number of arguments
/// @param[in] argv The arguments
/// @return See ecf::test::run_tests()
///
int main(int argc, char* argv[]) {
    return ecf::test::run_tests(argc, argv);
}
#endif
