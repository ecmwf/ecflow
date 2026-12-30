// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// @file
/// @brief The assertions and the registration of the C++ tests of ecFlow.
///
/// A test source includes this header. Exactly one source of each test program includes UnitTestMain.hpp instead,
/// which adds the function main() and runs the tests.
///

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <mutex>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ecf::test {

///
/// @brief A test suite, linked to the suite that encloses it.
///
struct Suite
{
    const char* name;    ///< Name of the suite; empty for the root
    const Suite* parent; ///< Enclosing suite; null for the root

    ///
    /// @brief Returns the full path of the suite.
    ///
    /// @return The names from the outermost suite, separated by '/'; empty for the root
    ///
    std::string path() const {
        if (!parent) {
            return {};
        }
        const auto outer = parent->path();
        return outer.empty() ? std::string{name} : outer + '/' + name;
    }
};

///
/// @brief The answer of a precondition: whether a test case can run and, when it cannot, the reason.
///
struct Precondition
{
    bool satisfied{true}; ///< Whether the test case can run
    std::string reason;   ///< Why the test case is skipped; empty when it can run
};

///
/// @brief The properties of a test case that change whether it runs.
///
struct Decorators
{
    bool disabled{false};                          ///< Whether the test case runs only when selected by name
    std::vector<std::string> dependencies;         ///< Paths of the test cases that have to pass before this one
    std::vector<Precondition (*)()> preconditions; ///< Checked, in order, just before the test case
};

///
/// @brief Merges two sets of properties.
///
/// @param[in] a The first set
/// @param[in] b The second set
/// @return The properties of both sets
///
inline Decorators operator*(Decorators a, const Decorators& b) {
    a.disabled = a.disabled || b.disabled;
    a.dependencies.insert(a.dependencies.end(), b.dependencies.begin(), b.dependencies.end());
    a.preconditions.insert(a.preconditions.end(), b.preconditions.begin(), b.preconditions.end());
    return a;
}

///
/// @brief Returns the property of a test case that runs only when it is selected by name.
///
/// @return The property
///
inline Decorators disabled() {
    Decorators decorators;
    decorators.disabled = true;
    return decorators;
}

///
/// @brief Returns the property of a test case that is skipped unless another one has passed.
///
/// @param[in] path Full path of the other test case
/// @return The property
///
inline Decorators depends_on(std::string path) {
    Decorators decorators;
    decorators.dependencies.push_back(std::move(path));
    return decorators;
}

///
/// @brief Returns the property of a test case that is skipped unless a condition holds.
///
/// @param[in] condition Function called just before the test case
/// @return The property
///
inline Decorators precondition(Precondition (*condition)()) {
    Decorators decorators;
    decorators.preconditions.push_back(condition);
    return decorators;
}

///
/// @brief The outcome of a test case.
///
enum class Outcome { not_run, passed, failed, skipped };

///
/// @brief A registered test case, and its results once it has run.
///
struct TestCase
{
    std::string path;                   ///< Full path: the suites and the name, separated by '/'
    const char* name;                   ///< Name, without the suites
    const char* file;                   ///< Source file that declares the test case
    int line;                           ///< Line of the declaration
    void (*run)();                      ///< Creates the fixture, and runs the body
    Decorators decorators;              ///< Properties that change whether it runs
    Outcome outcome{Outcome::not_run};  ///< Outcome of the run
    std::atomic<std::size_t> passed{0}; ///< Number of assertions that passed
    std::atomic<std::size_t> failed{0}; ///< Number of assertions that failed
    std::atomic<std::size_t> warned{0}; ///< Number of warnings raised
};

///
/// @brief A fixture created once, before the first test case, and destroyed after the last one.
///
struct GlobalFixture
{
    const char* file;        ///< Source file that registers the fixture
    int line;                ///< Line of the registration
    void* (*create)();       ///< Creates the fixture
    void (*setup)(void*);    ///< Calls the function setup() of the fixture, when it has one
    void (*teardown)(void*); ///< Calls the function teardown() of the fixture, when it has one
    void (*destroy)(void*);  ///< Destroys the fixture
};

///
/// @brief The state of the test program.
///
struct Program
{
    std::vector<TestCase*> cases;            ///< Test cases, in the order of registration; never freed
    std::vector<GlobalFixture> fixtures;     ///< Global fixtures, in the order of registration
    std::atomic<TestCase*> current{nullptr}; ///< Test case being run; null outside any
    int argc{0};                             ///< Number of arguments in argv
    std::vector<char*> argv;                 ///< Name of the program, the arguments given after '--', and null
    bool messages{false};                    ///< Whether warnings and messages are written
    std::mutex output;                       ///< Serialises the reports of failures
    std::atomic<std::size_t> failed{0};      ///< Number of assertions that failed outside any test case
};

///
/// @brief Returns the state of the test program.
///
/// @return The only instance; never destroyed, so that it outlives every thread and static object of the tests
///
inline Program& program() {
    static Program& instance = *new Program;
    return instance;
}

///
/// @brief Returns the test case being run.
///
/// @return The test case, or null outside any (for example, in a global fixture)
///
inline const TestCase* current_test() {
    return program().current;
}

///
/// @brief Registers a test case during the initialisation of the program.
///
struct RegisterCase
{
    ///
    /// @brief Registers a test case.
    ///
    /// @param[in] suite      Suite that contains the test case
    /// @param[in] name       Name of the test case
    /// @param[in] file       Source file that declares it
    /// @param[in] line       Line of the declaration
    /// @param[in] run        Creates the fixture, and runs the body
    /// @param[in] decorators Properties that change whether it runs
    ///
    RegisterCase(const Suite& suite,
                 const char* name,
                 const char* file,
                 int line,
                 void (*run)(),
                 Decorators decorators) {
        const auto outer = suite.path();
        auto path        = outer.empty() ? std::string{name} : outer + '/' + name;
        program().cases.push_back(new TestCase{std::move(path), name, file, line, run, std::move(decorators)});
    }
};

///
/// @brief Detects whether a global fixture has the function setup().
///
/// @tparam T The fixture
///
template <typename T, typename = void>
struct HasSetup : std::false_type
{
};

///
/// @brief Specialisation for the fixtures that have the function.
///
/// @tparam T The fixture
///
template <typename T>
struct HasSetup<T, std::void_t<decltype(std::declval<T&>().setup())>> : std::true_type
{
};

///
/// @brief Detects whether a global fixture has the function teardown().
///
/// @tparam T The fixture
///
template <typename T, typename = void>
struct HasTeardown : std::false_type
{
};

///
/// @brief Specialisation for the fixtures that have the function.
///
/// @tparam T The fixture
///
template <typename T>
struct HasTeardown<T, std::void_t<decltype(std::declval<T&>().teardown())>> : std::true_type
{
};

///
/// @brief Registers a global fixture during the initialisation of the program.
///
/// @tparam T The fixture
///
template <typename T>
struct RegisterGlobalFixture
{
    ///
    /// @brief Registers the fixture.
    ///
    /// @param[in] file Source file that registers it
    /// @param[in] line Line of the registration
    ///
    RegisterGlobalFixture(const char* file, int line) {
        GlobalFixture fixture{};
        fixture.file   = file;
        fixture.line   = line;
        fixture.create = []() -> void* { return new T; };
        fixture.setup  = []([[maybe_unused]] void* pointer) {
            if constexpr (HasSetup<T>::value) {
                static_cast<T*>(pointer)->setup();
            }
        };
        fixture.teardown = []([[maybe_unused]] void* pointer) {
            if constexpr (HasTeardown<T>::value) {
                static_cast<T*>(pointer)->teardown();
            }
        };
        fixture.destroy = [](void* pointer) { delete static_cast<T*>(pointer); };
        program().fixtures.push_back(fixture);
    }
};

///
/// @brief Ends a test case after a failed requirement.
///
/// It is not derived from std::exception, so that a test that expects one does not catch it.
///
struct Abort
{
};

///
/// @brief The consequence of an assertion that does not hold.
///
enum class Severity {
    warn,   ///< Recorded only
    check,  ///< The test case fails, and continues
    require ///< The test case fails, and ends
};

///
/// @brief Builds the text of a message from a stream expression.
///
class Text {
public:
    ///
    /// @brief Appends a value.
    ///
    /// @tparam T Type of the value; it has a stream operator
    /// @param[in] value The value
    /// @return This text
    ///
    template <typename T>
    Text& operator<<(const T& value) {
        out_ << value;
        return *this;
    }

    ///
    /// @brief Appends a manipulator, such as std::endl.
    ///
    /// @param[in] manipulator The manipulator
    /// @return This text
    ///
    Text& operator<<(std::ostream& (*manipulator)(std::ostream&)) {
        out_ << manipulator;
        return *this;
    }

    ///
    /// @brief Returns the text built.
    ///
    /// @return The text
    ///
    std::string str() const { return out_.str(); }

private:
    std::ostringstream out_; ///< The text built so far
};

///
/// @brief The message of an assertion, given by its parts: {"found ", value, ", expected ", 2}.
///
class Message {
public:
    ///
    /// @brief Joins the parts, without anything between them.
    ///
    /// The conversion is implicit, so that an assertion accepts the parts in braces, and a single part without them.
    /// A message has at least one part: empty braces do not compile.
    ///
    /// @tparam First Type of the first part; it has a stream operator
    /// @tparam Rest  Types of the other parts; each has a stream operator
    /// @param[in] first The first part
    /// @param[in] rest  The other parts
    ///
    template <typename First, typename... Rest>
    Message(const First& first, const Rest&... rest) { // NOLINT(google-explicit-constructor)
        std::ostringstream out;
        ((out << first) << ... << rest);
        text_ = out.str();
    }

    ///
    /// @brief Returns the text of the message.
    ///
    /// @return The text
    ///
    const std::string& text() const { return text_; }

private:
    std::string text_; ///< The parts, joined
};

///
/// @brief The descriptions attached to the assertions of a thread.
///
struct Context
{
    std::vector<std::string> scopes; ///< Descriptions of the enclosing blocks, the outermost first
    std::vector<std::string> next;   ///< Descriptions that apply only to the next assertion
    std::vector<std::string> left;   ///< Descriptions of the blocks left by the last exception, the outermost first
};

///
/// @brief Returns the descriptions attached to the assertions of the current thread.
///
/// @return The instance of the thread
///
inline Context& context() {
    thread_local Context instance;
    return instance;
}

///
/// @brief Describes the assertions made during its lifetime.
///
class ContextScope {
public:
    ///
    /// @brief Adds the description.
    ///
    /// @param[in] text The description, written with each failure
    ///
    explicit ContextScope(std::string text)
        : exceptions_{std::uncaught_exceptions()} {
        context().scopes.push_back(std::move(text));
        context().left.clear();
    }

    ///
    /// @brief Removes the description.
    ///
    /// When an exception leaves the block, the description is kept for the report of an exception that escapes from the
    /// test case, until the next assertion or described block.
    ///
    ~ContextScope() {
        auto& all = context();
        if (std::uncaught_exceptions() > exceptions_) {
            all.left.insert(all.left.begin(), std::move(all.scopes.back()));
        }
        all.scopes.pop_back();
    }

    ///
    /// @brief Not copyable: each instance removes the description it added.
    ///
    ContextScope(const ContextScope&) = delete;

    ///
    /// @brief Not assignable: each instance removes the description it added.
    ///
    ContextScope& operator=(const ContextScope&) = delete;

private:
    int exceptions_; ///< Number of exceptions in flight at the start of the block
};

///
/// @brief Records an assertion that holds.
///
inline void pass() {
    if (auto test = program().current.load(std::memory_order_relaxed)) {
        test->passed.fetch_add(1, std::memory_order_relaxed);
    }
    context().next.clear();
    context().left.clear();
}

///
/// @brief Records an assertion that does not hold, and writes it. Defined by the runner, in UnitTestMain.hpp.
///
/// @param[in] severity The consequence
/// @param[in] file     Source file of the assertion
/// @param[in] line     Line of the assertion
/// @param[in] text     Description of the failure
/// @throws Abort if @p severity is Severity::require
///
void fail(Severity severity, const char* file, int line, const std::string& text);

///
/// @brief Records a requirement that does not hold, and ends the test case.
///
/// @param[in] file Source file of the assertion
/// @param[in] line Line of the assertion
/// @param[in] text Description of the failure
/// @throws Abort always
///
[[noreturn]] inline void fail_and_end(const char* file, int line, const std::string& text) {
    fail(Severity::require, file, line, text);
    throw Abort{};
}

///
/// @brief Records a check that does not hold, with a message.
///
/// @param[in] message The message
/// @param[in] file    Source file of the assertion
/// @param[in] line    Line of the assertion
///
inline void check_failed(const Message& message, const char* file, int line) {
    fail(Severity::check, file, line, message.text());
}

///
/// @brief Records a requirement that does not hold, with a message, and ends the test case.
///
/// @param[in] message The message
/// @param[in] file    Source file of the assertion
/// @param[in] line    Line of the assertion
/// @throws Abort always
///
[[noreturn]] inline void require_failed(const Message& message, const char* file, int line) {
    fail_and_end(file, line, message.text());
}

///
/// @brief Records a warning, with a message.
///
/// @param[in] message The message
/// @param[in] file    Source file of the assertion
/// @param[in] line    Line of the assertion
///
inline void warn_failed(const Message& message, const char* file, int line) {
    fail(Severity::warn, file, line, message.text());
}

///
/// @brief Checks that a condition holds.
///
/// @param[in] holds     Whether the condition holds
/// @param[in] condition Text of the condition
/// @param[in] file      Source file of the assertion
/// @param[in] line      Line of the assertion
///
inline void check(bool holds, const char* condition, const char* file, int line) {
    if (holds) {
        pass();
    }
    else {
        fail(Severity::check, file, line, std::string{"check "} + condition + " has failed");
    }
}

///
/// @brief Requires that a condition holds.
///
/// @param[in] holds     Whether the condition holds
/// @param[in] condition Text of the condition
/// @param[in] file      Source file of the assertion
/// @param[in] line      Line of the assertion
/// @throws Abort if the condition does not hold
///
inline void require(bool holds, const char* condition, const char* file, int line) {
    if (holds) {
        pass();
    }
    else {
        fail_and_end(file, line, std::string{"critical check "} + condition + " has failed");
    }
}

///
/// @brief Whether a type is a C string, compared by content.
///
/// @tparam T The type
///
template <typename T>
inline constexpr bool is_c_string =
    std::is_same_v<std::decay_t<T>, const char*> || std::is_same_v<std::decay_t<T>, char*>;

///
/// @brief Writes a value compared by an assertion.
///
/// @tparam T Type of the value; it has a stream operator
/// @param[in,out] out The text
/// @param[in] value The value
///
template <typename T>
void print(std::ostream& out, const T& value) {
    if constexpr (std::is_same_v<T, std::nullptr_t>) {
        out << "nullptr";
    }
    else if constexpr (std::is_floating_point_v<T>) {
        out.precision(std::numeric_limits<T>::max_digits10);
        out << value;
    }
    else if constexpr (std::is_pointer_v<T> && is_c_string<T>) {
        out << (value ? value : "null string");
    }
    else {
        out << value;
    }
}

///
/// @brief Compares two C strings by content; a null pointer comes before every string.
///
/// @param[in] l The first string, possibly null
/// @param[in] r The second string, possibly null
/// @return A negative value, zero or a positive value, as std::strcmp
///
inline int compare_c_strings(const char* l, const char* r) {
    if (l && r) {
        return std::strcmp(l, r);
    }
    return (l ? 1 : 0) - (r ? 1 : 0);
}

///
/// @brief Compares two values; two C strings are compared by content.
///
/// The operands keep their own types, as in the expression written in the test: a comparison of signed with unsigned
/// values gives the result of the language.
///
/// @tparam C Function object that compares two values of any type, such as std::equal_to<>
/// @tparam L Type of the left operand
/// @tparam R Type of the right operand
/// @param[in] l Left operand
/// @param[in] r Right operand
/// @return Whether the comparison holds
///
template <typename C, typename L, typename R>
bool holds(const L& l, const R& r) {
    if constexpr (is_c_string<L> && is_c_string<R>) {
        return C{}(compare_c_strings(l, r), 0);
    }
    else {
        return static_cast<bool>(C{}(l, r));
    }
}

///
/// @brief Checks a comparison, and writes both values when it does not hold.
///
/// @tparam C Function object that compares two values of any type, such as std::equal_to<>
/// @tparam L Type of the left operand
/// @tparam R Type of the right operand
/// @param[in] severity   The consequence of a failure
/// @param[in] file       Source file of the assertion
/// @param[in] line       Line of the assertion
/// @param[in] expression Text of the comparison
/// @param[in] opposite   Text of the opposite operator, written between the two values on failure
/// @param[in] l          Left operand
/// @param[in] r          Right operand
/// @throws Abort if the comparison does not hold and @p severity is Severity::require
///
template <typename C, typename L, typename R>
void compare(Severity severity,
             const char* file,
             int line,
             const char* expression,
             const char* opposite,
             const L& l,
             const R& r) {
    if (holds<C>(l, r)) {
        pass();
        return;
    }
    std::ostringstream out;
    out << "check " << expression << " has failed [";
    print(out, l);
    out << ' ' << opposite << ' ';
    print(out, r);
    out << ']';
    fail(severity, file, line, out.str());
}

///
/// @brief Checks that two sequences are equal, as a single assertion, and writes every difference.
///
/// @tparam L Iterator of the left sequence
/// @tparam R Iterator of the right sequence
/// @param[in] severity   The consequence of a failure
/// @param[in] file       Source file of the assertion
/// @param[in] line       Line of the assertion
/// @param[in] expression Text of the comparison
/// @param[in] l          Start of the left sequence
/// @param[in] l_end      End of the left sequence
/// @param[in] r          Start of the right sequence
/// @param[in] r_end      End of the right sequence
/// @throws Abort if the sequences differ and @p severity is Severity::require
///
template <typename L, typename R>
void compare_collections(Severity severity,
                         const char* file,
                         int line,
                         const char* expression,
                         L l,
                         L l_end,
                         R r,
                         R r_end) {
    std::ostringstream out;
    bool equal         = true;
    std::size_t common = 0;
    for (; l != l_end && r != r_end; ++l, ++r, ++common) {
        if (!holds<std::equal_to<>>(*l, *r)) {
            equal = false;
            out << "\n  mismatch at position " << common << ": [";
            print(out, *l);
            out << " != ";
            print(out, *r);
            out << ']';
        }
    }
    const auto l_size = common + static_cast<std::size_t>(std::distance(l, l_end));
    const auto r_size = common + static_cast<std::size_t>(std::distance(r, r_end));
    if (l_size != r_size) {
        equal = false;
        out << "\n  collections size mismatch: [" << l_size << " != " << r_size << ']';
    }
    if (equal) {
        pass();
        return;
    }
    fail(severity, file, line, std::string{"check "} + expression + " has failed" + out.str());
}

///
/// @brief Returns whether two numbers are close, relative to each of them.
///
/// An infinite number is not close to any other, not even to itself, as with Boost.Test.
///
/// @param[in] l       First number
/// @param[in] r       Second number
/// @param[in] percent Largest difference accepted, in percent of the number
/// @return True when the difference is within the limit for both numbers
///
inline bool is_close(double l, double r, double percent) {
    if (l == 0.0 || r == 0.0) {
        return l == r; // No difference is small relative to zero
    }
    const double difference = std::fabs(l - r);
    const double fraction   = percent / 100.0;
    // Divided, as a product can overflow: a difference that overflows is then never within the limit
    return difference / std::fabs(l) <= fraction && difference / std::fabs(r) <= fraction;
}

///
/// @brief Checks that a statement throws an exception of a given type, accepted by a predicate.
///
/// An exception of another type is not caught here: it ends the test case, which fails.
///
/// @tparam E Type of the exception, or of a base class of it
/// @tparam S Type of the statement
/// @tparam P Type of the predicate
/// @param[in] severity  The consequence of a failure
/// @param[in] file      Source file of the assertion
/// @param[in] line      Line of the assertion
/// @param[in] exception Text of the type of the exception
/// @param[in] statement Function that runs the statement
/// @param[in] predicate Function that receives the exception, and returns whether it is the expected one
/// @throws Abort if the assertion does not hold and @p severity is Severity::require
///
template <typename E, typename S, typename P>
void throws(Severity severity,
            const char* file,
            int line,
            const char* exception,
            const S& statement,
            const P& predicate) {
    try {
        statement();
    }
    catch (const E& caught) {
        if (predicate(caught)) {
            pass();
        }
        else {
            fail(severity, file, line, std::string{"incorrect exception "} + exception + " is caught");
        }
        return;
    }
    fail(severity, file, line, std::string{"exception "} + exception + " expected but not raised");
}

///
/// @brief Checks that a statement throws an exception of a given type.
///
/// @tparam E Type of the exception, or of a base class of it
/// @tparam S Type of the statement
/// @param[in] severity  The consequence of a failure
/// @param[in] file      Source file of the assertion
/// @param[in] line      Line of the assertion
/// @param[in] exception Text of the type of the exception
/// @param[in] statement Function that runs the statement
/// @throws Abort if the assertion does not hold and @p severity is Severity::require
///
template <typename E, typename S>
void throws(Severity severity, const char* file, int line, const char* exception, const S& statement) {
    throws<E>(severity, file, line, exception, statement, [](const E&) { return true; });
}

///
/// @brief Checks that a statement throws nothing.
///
/// A requirement that fails inside the statement still ends the test case, and is recorded only once.
///
/// @tparam S Type of the statement
/// @param[in] severity  The consequence of a failure
/// @param[in] file      Source file of the assertion
/// @param[in] line      Line of the assertion
/// @param[in] text      Text of the statement
/// @param[in] statement Function that runs the statement
/// @throws Abort if the assertion does not hold and @p severity is Severity::require
///
template <typename S>
void throws_nothing(Severity severity, const char* file, int line, const char* text, const S& statement) {
    try {
        statement();
    }
    catch (const Abort&) {
        throw;
    }
    catch (...) {
        fail(severity, file, line, std::string{"unexpected exception thrown by "} + text);
        return;
    }
    pass();
}

} // namespace ecf::test

///
/// @brief The root of the suites. Each suite hides it with its own instance, inside the namespace of the suite.
///
inline constexpr ecf::test::Suite ecf_test_suite{"", nullptr};

///
/// @brief The fixture of the test cases outside a suite with a fixture. Such a suite hides it with an alias.
///
struct EcfTestFixture
{
};

// clang-format off
// NOLINTBEGIN(bugprone-macro-parentheses)

//
// Suites and test cases
//

///
/// @brief Opens a test suite, closed by ECF_TEST_SUITE_END(). Suites can be nested.
///
/// @param NAME Name of the suite, also used as a namespace; a suite is opened only once in each source file
///
#define ECF_TEST_SUITE(NAME)                                                           \
    namespace NAME {                                                                   \
    static constexpr const ::ecf::test::Suite* ecf_test_outer_suite = &ecf_test_suite; \
    static constexpr ::ecf::test::Suite ecf_test_suite{#NAME, ecf_test_outer_suite};

///
/// @brief Opens a test suite, each test case of which derives from a fixture.
///
/// @param NAME    Name of the suite
/// @param FIXTURE The fixture, created anew for each test case
/// @see ECF_TEST_SUITE
///
#define ECF_TEST_SUITE_WITH(NAME, FIXTURE)                                             \
    namespace NAME {                                                                   \
    static constexpr const ::ecf::test::Suite* ecf_test_outer_suite = &ecf_test_suite; \
    static constexpr ::ecf::test::Suite ecf_test_suite{#NAME, ecf_test_outer_suite};   \
    using EcfTestFixture = FIXTURE;

///
/// @brief Closes the suite opened last.
///
#define ECF_TEST_SUITE_END() }

///
/// @brief Defines and registers a test case, followed by its body.
///
/// Used by ECF_TEST_CASE and ECF_TEST_CASE_WITH. The body is a member of the type, and thus reaches the members of the
/// fixture.
///
/// @param NAME       Name of the test case, also used as the name of a type
/// @param FIXTURE    Type from which the test case derives; created just before the body, and destroyed after it
/// @param DECORATORS Properties of the test case, each preceded by '*'; possibly empty
///
#define ECF_TEST_DEFINE_CASE(NAME, FIXTURE, DECORATORS)                                                        \
    struct NAME : public FIXTURE                                                                               \
    {                                                                                                          \
        void ecf_test_body();                                                                                  \
        static void ecf_test_run() {                                                                           \
            NAME instance;                                                                                     \
            instance.ecf_test_body();                                                                          \
        }                                                                                                      \
    };                                                                                                         \
    static const ::ecf::test::RegisterCase ecf_test_case_##NAME{                                               \
        ecf_test_suite, #NAME, __FILE__, __LINE__, &NAME::ecf_test_run, ::ecf::test::Decorators{} DECORATORS}; \
    void NAME::ecf_test_body()

///
/// @brief Defines a test case without properties. Used by ECF_TEST_CASE.
///
/// @param NAME Name of the test case
///
#define ECF_TEST_PLAIN_CASE(NAME) ECF_TEST_DEFINE_CASE(NAME, EcfTestFixture, )

///
/// @brief Defines a test case with properties. Used by ECF_TEST_CASE.
///
/// @param NAME       Name of the test case
/// @param DECORATORS Properties of the test case, each preceded by '*'
///
#define ECF_TEST_DECORATED_CASE(NAME, DECORATORS) ECF_TEST_DEFINE_CASE(NAME, EcfTestFixture, DECORATORS)

///
/// @brief Gives its third argument. ECF_TEST_CASE uses it to choose a macro from the number of its own arguments.
///
/// @param A        Ignored
/// @param B        Ignored
/// @param SELECTED The result
/// @param ...      Ignored
///
#define ECF_TEST_SELECT(A, B, SELECTED, ...) SELECTED

///
/// @brief Declares a test case, followed by its body: ECF_TEST_CASE(name) { ... }
///
/// The runner writes the full name of the test case before it starts.
///
/// @param ... The name, unique in its suite, and optionally the properties of the test case, each preceded by '*':
///            ECF_TEST_CASE(name, *ecf::test::disabled())
/// @see ecf::test::disabled, ecf::test::depends_on, ecf::test::precondition
///
#define ECF_TEST_CASE(...) \
    ECF_TEST_SELECT(__VA_ARGS__, ECF_TEST_DECORATED_CASE, ECF_TEST_PLAIN_CASE, _)(__VA_ARGS__)

///
/// @brief Declares a test case that derives from a fixture.
///
/// @param NAME    Name of the test case
/// @param FIXTURE The fixture, used instead of the one of the suite
/// @see ECF_TEST_CASE
///
#define ECF_TEST_CASE_WITH(NAME, FIXTURE) ECF_TEST_DEFINE_CASE(NAME, FIXTURE, )

///
/// @brief Registers a fixture created once, before the first test case, and destroyed after the last one.
///
/// @param FIXTURE The fixture; its functions setup() and teardown() are called, when it has them. teardown() is also
///                called after a setup() that failed.
///
#define ECF_TEST_GLOBAL_FIXTURE(FIXTURE) \
    static const ::ecf::test::RegisterGlobalFixture<FIXTURE> ecf_test_fixture_##FIXTURE(__FILE__, __LINE__)

//
// Assertions
//
// ECF_CHECK_* records a failure, and the test case continues; ECF_REQUIRE_* also ends the test case. The forms
// that end with M have a message, evaluated only on failure: it has no side effect.
//
// Each macro only captures what a function cannot, which is the location, the text of the arguments, and the evaluation
// of a message or a statement at the right moment. The functions of ecf::test do the rest.
//

///
/// @brief Checks that a condition holds.
///
/// @param P The condition, evaluated once
///
#define ECF_CHECK(P) ::ecf::test::check(static_cast<bool>(P), #P, __FILE__, __LINE__)

///
/// @brief Requires that a condition holds.
///
/// @param P The condition, evaluated once
///
#define ECF_REQUIRE(P) ::ecf::test::require(static_cast<bool>(P), #P, __FILE__, __LINE__)

///
/// @brief Checks that a condition holds, and writes a message otherwise.
///
/// @param P   The condition, evaluated once
/// @param ... The message, evaluated only on failure: its parts in braces, {"found ", value}, or a single part
///
#define ECF_CHECKM(P, ...) \
    (static_cast<bool>(P) ? ::ecf::test::pass() : ::ecf::test::check_failed(__VA_ARGS__, __FILE__, __LINE__))

///
/// @brief Requires that a condition holds, and writes a message otherwise.
///
/// @param P   The condition, evaluated once
/// @param ... The message, evaluated only on failure: its parts in braces, {"found ", value}, or a single part
///
#define ECF_REQUIREM(P, ...) \
    (static_cast<bool>(P) ? ::ecf::test::pass() : ::ecf::test::require_failed(__VA_ARGS__, __FILE__, __LINE__))

///
/// @brief Records a warning, without a failure, when a condition does not hold.
///
/// @param P   The condition, evaluated once
/// @param ... The message, evaluated only on failure: its parts in braces, {"found ", value}, or a single part
///
#define ECF_WARNM(P, ...) \
    (static_cast<bool>(P) ? ::ecf::test::pass() : ::ecf::test::warn_failed(__VA_ARGS__, __FILE__, __LINE__))

///
/// @brief Records a failure with a message, and ends the test case.
///
/// @param MESSAGE Text, as a stream expression: "found " << value
///
#define ECF_FAIL(MESSAGE) ::ecf::test::fail_and_end(__FILE__, __LINE__, (::ecf::test::Text{} << MESSAGE).str())

///
/// @brief Checks that two values are equal; C strings are compared by content.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_EQUAL(L, R)                                                               \
    ::ecf::test::compare<std::equal_to<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " == " #R, "!=", L, R)

///
/// @brief Checks that two values are different; C strings are compared by content.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_NE(L, R)                                                                      \
    ::ecf::test::compare<std::not_equal_to<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " != " #R, "==", L, R)

///
/// @brief Checks that the first value is less than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_LT(L, R)                                                              \
    ::ecf::test::compare<std::less<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " < " #R, ">=", L, R)

///
/// @brief Checks that the first value is not greater than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_LE(L, R)                                                                    \
    ::ecf::test::compare<std::less_equal<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " <= " #R, ">", L, R)

///
/// @brief Checks that the first value is greater than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_GT(L, R)                                                                 \
    ::ecf::test::compare<std::greater<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " > " #R, "<=", L, R)

///
/// @brief Checks that the first value is not less than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_CHECK_GE(L, R)                                                                       \
    ::ecf::test::compare<std::greater_equal<>>(::ecf::test::Severity::check, __FILE__, __LINE__, \
        #L " >= " #R, "<", L, R)

///
/// @brief Requires that two values are equal; C strings are compared by content.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_EQUAL(L, R)                                                               \
    ::ecf::test::compare<std::equal_to<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " == " #R, "!=", L, R)

///
/// @brief Requires that two values are different; C strings are compared by content.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_NE(L, R)                                                                      \
    ::ecf::test::compare<std::not_equal_to<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " != " #R, "==", L, R)

///
/// @brief Requires that the first value is less than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_LT(L, R)                                                              \
    ::ecf::test::compare<std::less<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " < " #R, ">=", L, R)

///
/// @brief Requires that the first value is not greater than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_LE(L, R)                                                                    \
    ::ecf::test::compare<std::less_equal<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " <= " #R, ">", L, R)

///
/// @brief Requires that the first value is greater than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_GT(L, R)                                                                 \
    ::ecf::test::compare<std::greater<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " > " #R, "<=", L, R)

///
/// @brief Requires that the first value is not less than the second.
///
/// @param L First value, evaluated once
/// @param R Second value, evaluated once
///
#define ECF_REQUIRE_GE(L, R)                                                                       \
    ::ecf::test::compare<std::greater_equal<>>(::ecf::test::Severity::require, __FILE__, __LINE__, \
        #L " >= " #R, "<", L, R)

///
/// @brief Checks that two numbers differ by no more than a percentage of each of them.
///
/// @param L       First number
/// @param R       Second number
/// @param PERCENT Largest difference accepted, in percent: 1.0 stands for 1%
///
#define ECF_CHECK_CLOSE(L, R, PERCENT)    \
    (::ecf::test::is_close(L, R, PERCENT) \
         ? ::ecf::test::pass()            \
         : ::ecf::test::fail(::ecf::test::Severity::check, __FILE__, __LINE__, #L " is not close to " #R))

///
/// @brief Checks that two sequences, each given by its start and its end, are equal.
///
/// @param L     Iterator to the start of the first sequence
/// @param L_END Iterator to the end of the first sequence
/// @param R     Iterator to the start of the second sequence
/// @param R_END Iterator to the end of the second sequence
///
#define ECF_CHECK_EQUAL_COLLECTIONS(L, L_END, R, R_END)                                  \
    ::ecf::test::compare_collections(::ecf::test::Severity::check, __FILE__, __LINE__,   \
                                     "{ " #L ", " #L_END " } == { " #R ", " #R_END " }", \
                                     L, L_END, R, R_END)

///
/// @brief Checks that a statement throws an exception of a given type.
///
/// @param STATEMENT The statement
/// @param EXCEPTION Type of the exception, or of a base class of it
///
#define ECF_CHECK_THROW(STATEMENT, EXCEPTION) \
    ::ecf::test::throws<EXCEPTION>(::ecf::test::Severity::check, __FILE__, __LINE__, #EXCEPTION, [&] { STATEMENT; })

///
/// @brief Requires that a statement throws an exception of a given type.
///
/// @param STATEMENT The statement
/// @param EXCEPTION Type of the exception, or of a base class of it
///
#define ECF_REQUIRE_THROW(STATEMENT, EXCEPTION) \
    ::ecf::test::throws<EXCEPTION>(::ecf::test::Severity::require, __FILE__, __LINE__, #EXCEPTION, [&] { STATEMENT; })

///
/// @brief Checks that a statement throws an exception of a given type, accepted by a predicate.
///
/// @param STATEMENT The statement
/// @param EXCEPTION Type of the exception, or of a base class of it
/// @param PREDICATE Function that receives the exception, and returns whether it is the expected one; evaluated only
///                  when the exception is caught
///
#define ECF_CHECK_EXCEPTION(STATEMENT, EXCEPTION, PREDICATE)                              \
    ::ecf::test::throws<EXCEPTION>(                                                       \
        ::ecf::test::Severity::check, __FILE__, __LINE__, #EXCEPTION, [&] { STATEMENT; }, \
        [&](const EXCEPTION& ecf_test_exception) { return static_cast<bool>(PREDICATE(ecf_test_exception)); })

///
/// @brief Checks that a statement throws nothing.
///
/// @param STATEMENT The statement
///
#define ECF_CHECK_NO_THROW(STATEMENT) \
    ::ecf::test::throws_nothing(::ecf::test::Severity::check, __FILE__, __LINE__, #STATEMENT, [&] { STATEMENT; })

///
/// @brief Requires that a statement throws nothing.
///
/// @param STATEMENT The statement
///
#define ECF_REQUIRE_NO_THROW(STATEMENT) \
    ::ecf::test::throws_nothing(::ecf::test::Severity::require, __FILE__, __LINE__, #STATEMENT, [&] { STATEMENT; })

//
// Descriptions and messages
//

///
/// @brief Describes the block that follows; the text is written with each failure in it, and with an exception that
/// escapes from it.
///
/// @param MESSAGE Text, as a stream expression: "found " << value; always evaluated
///
#define ECF_TEST_CONTEXT(MESSAGE)                                                                          \
    if (const ::ecf::test::ContextScope ecf_test_context{(::ecf::test::Text{} << MESSAGE).str()}; false) { \
    }                                                                                                      \
    else

///
/// @brief Describes the next assertion; the text is written if it fails.
///
/// @param MESSAGE Text, as a stream expression: "found " << value; always evaluated
///
#define ECF_TEST_INFO(MESSAGE) ::ecf::test::context().next.push_back((::ecf::test::Text{} << MESSAGE).str())

///
/// @brief Writes a message, when the option --log_level=message is given.
///
/// @param MESSAGE Text, as a stream expression: "found " << value; evaluated only when written
///
#define ECF_TEST_MESSAGE(MESSAGE)                                             \
    do {                                                                      \
        if (::ecf::test::program().messages) {                                \
            std::cout << (::ecf::test::Text{} << MESSAGE).str() << std::endl; \
        }                                                                     \
    } while (0)

// NOLINTEND(bugprone-macro-parentheses)
// clang-format on
