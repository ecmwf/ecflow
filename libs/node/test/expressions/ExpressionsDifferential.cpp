// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ExpressionsDifferential.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <unistd.h>
#include <utility>

#include <nlohmann/json.hpp>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>

#include "ecflow/node/ExprAst.hpp"
#include "ecflow/node/ExprDuplicate.hpp"
#include "ecflow/node/ExprParserV1.hpp"
#include "ecflow/node/ExprParserV2.hpp"

namespace ecf::test::expressions {

//
// Outcomes
//

const char* to_string(OutcomeKind kind) {
    switch (kind) {
        case OutcomeKind::Accepted:
            return "accepted";
        case OutcomeKind::AcceptedWithoutAst:
            return "accepted-without-ast";
        case OutcomeKind::Rejected:
            return "rejected";
        case OutcomeKind::Threw:
            return "threw";
        case OutcomeKind::Crashed:
            return "crashed";
        case OutcomeKind::TimedOut:
            return "timed-out";
        case OutcomeKind::NotRun:
            return "not-run";
    }
    return "?";
}

bool ParseOutcome::operator==(const ParseOutcome& other) const {
    return kind == other.kind && flat == other.flat && bracketed == other.bracketed && structure == other.structure;
}

namespace {

void dump_into(const Ast* ast, std::string& out) {
    if (ast == nullptr) {
        out += "null";
        return;
    }
    if (const auto* function = dynamic_cast<const AstFunction*>(ast); function != nullptr) {
        out += "function{";
        out += function->ft() == AstFunction::DATE_TO_JULIAN ? "date_to_julian" : "julian_to_date";
        out += "}(";
        dump_into(function->arg(), out);
        out += ")";
        return;
    }
    if (dynamic_cast<const AstInstant*>(ast) != nullptr) {
        // AstInstant reports the same type() as AstInteger; keep the two apart.
        out += "instant{";
        out += ast->expression();
        out += "}";
        return;
    }
    if (ast->isleaf()) {
        out += ast->type();
        out += "{";
        out += ast->expression();
        out += "}";
        return;
    }
    out += ast->type();
    out += "(";
    dump_into(ast->left(), out);
    if (ast->right() != nullptr) {
        out += ",";
        dump_into(ast->right(), out);
    }
    out += ")";
}

template <typename Parser>
ParseOutcome parse_with(const std::string& input) {
    // Flush the process-wide duplicate-AST cache: the destructor clears it, whatever happens below.
    ExprDuplicate reclaim;

    ParseOutcome outcome;
    try {
        Parser parser(input);
        std::string error;
        const bool ok = parser.doParse(error);
        if (!ok) {
            outcome.kind = OutcomeKind::Rejected;
        }
        else if (const AstTop* ast = parser.getAst(); ast == nullptr) {
            outcome.kind = OutcomeKind::AcceptedWithoutAst;
        }
        else {
            outcome.kind = OutcomeKind::Accepted;
            std::ostringstream flat;
            ast->print_flat(flat, false);
            outcome.flat = flat.str();
            std::ostringstream bracketed;
            ast->print_flat(bracketed, true);
            outcome.bracketed = bracketed.str();
            outcome.structure = dump_structure(ast);
        }
    }
    catch (const std::exception& e) {
        outcome        = ParseOutcome{};
        outcome.kind   = OutcomeKind::Threw;
        outcome.detail = e.what();
    }
    catch (...) {
        outcome        = ParseOutcome{};
        outcome.kind   = OutcomeKind::Threw;
        outcome.detail = "unknown exception";
    }
    return outcome;
}

} // namespace

ParseOutcome parse_with_v1(const std::string& input) {
    return parse_with<ecf::expression::v1::ExprParser>(input);
}

ParseOutcome parse_with_v2(const std::string& input) {
    return parse_with<ecf::expression::v2::ExprParser>(input);
}

std::string dump_structure(const Ast* ast) {
    std::string out;
    dump_into(ast, out);
    return out;
}

std::string difference_cause(const ParseOutcome& v1, const ParseOutcome& v2) {
    using K = OutcomeKind;
    if (v1.kind == K::Crashed) {
        return "V1 crash";
    }
    if (v2.kind == K::Crashed) {
        return "V2 crash";
    }
    if (v1.kind == K::TimedOut) {
        return "V1 timeout";
    }
    if (v2.kind == K::TimedOut) {
        return "V2 timeout";
    }
    if (v1.kind != v2.kind) {
        if (v1.kind == K::Threw) {
            return "V1 exception";
        }
        if (v2.kind == K::Threw) {
            return "V2 exception";
        }
        if (v1.kind == K::Accepted && v2.kind == K::Rejected) {
            return "V1 accepts, V2 rejects";
        }
        if (v1.kind == K::Rejected && v2.kind == K::Accepted) {
            return "V1 rejects, V2 accepts";
        }
        return "accepted without AST";
    }
    if (v1.kind != K::Accepted) {
        return {};
    }
    if (v1.structure != v2.structure) {
        return "AST structure differs";
    }
    if (v1.flat != v2.flat) {
        return "flat rendering differs";
    }
    if (v1.bracketed != v2.bracketed) {
        return "bracketed rendering differs";
    }
    return {};
}

const char* to_string(Verdict verdict) {
    switch (verdict) {
        case Verdict::Agree:
            return "agree";
        case Verdict::ExpectedDeviation:
            return "expected deviation";
        case Verdict::Open:
            return "open";
        case Verdict::Unexplained:
            return "unexplained";
        case Verdict::MissingDeviation:
            return "missing deviation";
    }
    return "?";
}

Classification classify_plainly(const std::string& /*input*/, const ParseOutcome& v1, const ParseOutcome& v2) {
    std::string cause = difference_cause(v1, v2);
    if (cause.empty()) {
        return {};
    }
    return {Verdict::Unexplained, "unexplained: " + cause};
}

std::string escape(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const unsigned char c : text) {
        switch (c) {
            case '\\':
                out += "\\\\";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            default:
                if (c < 0x20 || c >= 0x7f) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\x%02x", static_cast<unsigned>(c));
                    out += buffer;
                }
                else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

std::string unescape(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\' || i + 1 == text.size()) {
            out += text[i];
            continue;
        }
        const char c = text[++i];
        if (c == 't') {
            out += '\t';
        }
        else if (c == 'n') {
            out += '\n';
        }
        else if (c == 'r') {
            out += '\r';
        }
        else if (c == '\\') {
            out += '\\';
        }
        else if (c == 'x' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) != 0 &&
                 std::isxdigit(static_cast<unsigned char>(text[i + 2])) != 0) {
            out += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        }
        else {
            out += '\\';
            out += c;
        }
    }
    return out;
}

//
// Exhaustive enumeration (T1)
//

std::vector<std::string> default_alphabet() {
    return {
        // Names, including keyword-shaped and numeric ones
        "a",
        "b",
        "complete",
        "set",
        "12",
        "1",
        // Paths
        "/s/a",
        "../a",
        "./a",
        // Variables
        "a:v",
        ":v",
        // Boolean operators
        "not",
        "!",
        "~",
        "and",
        "or",
        "&&",
        "||",
        // Groups
        "(",
        ")",
        // Comparisons
        "==",
        "!=",
        "<",
        ">=",
        "eq",
        // States (complete and set are listed with the names)
        "aborted",
        "clear",
        // Arithmetic
        "+",
        "/",
    };
}

namespace {

bool is_word_char(char c) {
    const auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '_';
}

std::size_t checked_power(std::size_t base, std::size_t exponent) {
    std::size_t result = 1;
    for (std::size_t i = 0; i < exponent; ++i) {
        if (result > static_cast<std::size_t>(-1) / base) {
            throw std::runtime_error("EnumerationSource: the enumeration is too large");
        }
        result *= base;
    }
    return result;
}

} // namespace

EnumerationSource::EnumerationSource(std::vector<std::string> alphabet, std::size_t max_length)
    : alphabet_(std::move(alphabet)) {
    if (alphabet_.empty()) {
        throw std::runtime_error("EnumerationSource: the alphabet is empty");
    }
    std::size_t total = 0;
    offsets_.push_back(0);
    for (std::size_t length = 1; length <= max_length; ++length) {
        total += 2 * checked_power(alphabet_.size(), length);
        offsets_.push_back(total);
    }
}

std::size_t EnumerationSource::size() const {
    return offsets_.back();
}

std::optional<std::string> EnumerationSource::at(std::size_t index) const {
    const auto upper    = std::upper_bound(offsets_.begin(), offsets_.end(), index);
    const auto length   = static_cast<std::size_t>(upper - offsets_.begin());
    const std::size_t n = checked_power(alphabet_.size(), length);
    std::size_t rest    = index - offsets_[length - 1];
    const bool glued    = rest >= n;
    rest %= n;

    std::vector<const std::string*> tokens(length);
    for (std::size_t i = length; i-- > 0;) {
        tokens[i] = &alphabet_[rest % alphabet_.size()];
        rest /= alphabet_.size();
    }

    std::string spaced;
    std::string joined;
    bool differs = false;
    for (std::size_t i = 0; i < length; ++i) {
        if (i > 0) {
            spaced += ' ';
            if (is_word_char(joined.back()) && is_word_char(tokens[i]->front())) {
                joined += ' ';
            }
            else {
                differs = true;
            }
        }
        spaced += *tokens[i];
        joined += *tokens[i];
    }
    if (!glued) {
        return spaced;
    }
    if (!differs) {
        return std::nullopt;
    }
    return joined;
}

//
// Weighted grammar-based random generation (T2)
//

namespace {

///
/// @brief Small deterministic pseudo-random generator (SplitMix64).
///
class Rng {
public:
    explicit Rng(std::uint64_t seed)
        : state_(seed) {}

    std::uint64_t next() {
        std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
        z               = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
        z               = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31U);
    }
    std::size_t below(std::size_t n) { return static_cast<std::size_t>(next() % n); }
    std::size_t between(std::size_t lo, std::size_t hi) { return lo + below(hi - lo + 1); }
    double unit() { return static_cast<double>(next() >> 11U) * (1.0 / 9007199254740992.0); }
    bool chance(double p) { return unit() < p; }
    template <typename T>
    const T& pick(const std::vector<T>& values) {
        return values[below(values.size())];
    }

private:
    std::uint64_t state_;
};

using Tokens = std::vector<std::string>;

const Tokens k_names       = {"a", "b", "t", "x", "12", "007", "a.b", "_a", "nota", "andy", "x1"};
const Tokens k_named_words = {"complete", "set", "clear", "and", "or", "not", "eq", "aborted", "active", "T", "e"};
const Tokens k_states      = {"complete", "aborted", "queued", "active", "submitted", "unknown"};
const Tokens k_variables   = {"v", "YMD", "ev", "e1", "ev_wgt", "x"};
const Tokens k_integers    = {"0", "1", "2", "10", "42", "0740", "20240101", "100"};
const Tokens k_equality    = {"==", "!=", "eq", "ne"};
const Tokens k_relational  = {"<", ">", "<=", ">=", "lt", "gt", "le", "ge"};
const Tokens k_arithmetic  = {"+", "-", "*", "/", "%"};
const Tokens k_nots        = {"not", "!", "~"};
const Tokens k_ands        = {"and", "AND", "&&"};
const Tokens k_ors         = {"or", "OR", "||"};
const Tokens k_flags       = {"late", "zombie", "archived"};
const Tokens k_calendar    = {"cal::date_to_julian", "cal::julian_to_date"};

class Generator {
public:
    explicit Generator(Rng& rng)
        : rng_(rng) {}

    std::string name() { return rng_.chance(0.2) ? rng_.pick(k_named_words) : rng_.pick(k_names); }

    std::string path() {
        const double r = rng_.unit();
        if (r < 0.30) {
            return name();
        }
        if (r < 0.55) {
            return "/s/" + name();
        }
        if (r < 0.70) {
            return "../" + name();
        }
        if (r < 0.82) {
            return "./" + name();
        }
        if (r < 0.92) {
            return "/s/f/" + name();
        }
        if (r < 0.97) {
            return "../../" + name();
        }
        return rng_.pick(Tokens{"..", "../..", "/", ".", "/s/"});
    }

    void factor(Tokens& out, int depth) {
        const double r = rng_.unit();
        if (r < 0.20) {
            out.push_back(rng_.chance(0.01) ? "3000000000" : rng_.pick(k_integers));
        }
        else if (r < 0.40) {
            out.push_back(path() + ":" + rng_.pick(k_variables));
        }
        else if (r < 0.55) {
            out.push_back(":" + rng_.pick(k_variables));
        }
        else if (r < 0.60) {
            out.push_back(path() + "<flag>" + rng_.pick(k_flags));
        }
        else if (r < 0.64) {
            out.push_back(rng_.pick(k_calendar));
            out.emplace_back("(");
            factor(out, depth + 1);
            out.emplace_back(")");
        }
        else if (r < 0.68) {
            out.emplace_back(rng_.chance(0.9) ? "20240101T000000" : "20241399T999999");
        }
        else if (r < 0.80 && depth < 4) {
            out.emplace_back("(");
            calc(out, depth + 1);
            out.emplace_back(")");
        }
        else if (r < 0.84) {
            out.push_back(path());
        }
        else {
            out.push_back(rng_.pick(k_integers));
        }
    }

    void calc(Tokens& out, int depth) {
        factor(out, depth);
        while (rng_.chance(0.3)) {
            out.push_back(rng_.pick(k_arithmetic));
            factor(out, depth + 1);
        }
    }

    void comparison(Tokens& out, int depth) {
        const double r = rng_.unit();
        if (r < 0.35) {
            out.push_back(path());
            out.push_back(rng_.pick(k_equality));
            out.push_back(rng_.chance(0.02) ? "suspended" : rng_.pick(k_states));
            return;
        }
        if (r < 0.47) {
            out.push_back(path() + ":" + rng_.pick(k_variables));
            out.push_back(rng_.pick(k_equality));
            out.emplace_back(rng_.chance(0.5) ? "set" : "clear");
            return;
        }
        calc(out, depth);
        if (r < 0.52) {
            return; // bare arithmetic term
        }
        do {
            out.push_back(rng_.chance(0.5) ? rng_.pick(k_equality) : rng_.pick(k_relational));
            if (rng_.chance(0.1)) {
                out.push_back(rng_.pick(k_nots));
            }
            calc(out, depth);
        } while (rng_.chance(0.08)); // chained comparisons
    }

    void term(Tokens& out, int depth) {
        if (rng_.chance(0.3)) {
            out.push_back(rng_.pick(k_nots));
        }
        if (depth < 5 && rng_.chance(0.3)) {
            out.emplace_back("(");
            expression(out, depth + 1);
            out.emplace_back(")");
            return;
        }
        comparison(out, depth);
    }

    void expression(Tokens& out, int depth) {
        term(out, depth);
        const double more = depth < 3 ? 0.5 : 0.3;
        while (rng_.chance(more)) {
            out.push_back(rng_.chance(0.5) ? rng_.pick(k_ands) : rng_.pick(k_ors));
            term(out, depth);
        }
    }

    void deep_nesting(Tokens& out) {
        const std::size_t depth = rng_.between(10, 120);
        const std::size_t kind  = rng_.below(3);
        std::size_t open        = 0;
        for (std::size_t i = 0; i < depth; ++i) {
            if (kind == 0 || (kind == 2 && rng_.chance(0.5))) {
                out.emplace_back("(");
                ++open;
            }
            else {
                out.push_back(rng_.pick(k_nots));
                if (kind == 2) {
                    continue;
                }
                out.emplace_back("(");
                ++open;
            }
        }
        comparison(out, 0);
        for (std::size_t i = 0; i < open; ++i) {
            out.emplace_back(")");
        }
    }

    void long_chain(Tokens& out) {
        const std::size_t terms = rng_.between(20, 200);
        const bool mixed        = rng_.chance(0.6);
        const bool ands         = rng_.chance(0.5);
        for (std::size_t i = 0; i < terms; ++i) {
            if (i > 0) {
                const bool use_and = mixed ? rng_.chance(0.5) : ands;
                out.push_back(use_and ? rng_.pick(k_ands) : rng_.pick(k_ors));
            }
            term(out, 4);
        }
    }

    std::string join(const Tokens& tokens) {
        std::string out;
        for (const auto& token : tokens) {
            if (!out.empty()) {
                const bool words = is_word_char(out.back()) && is_word_char(token.front());
                if (rng_.chance(0.01)) {
                    out += rng_.pick(Tokens{"\t", "  ", "\n", " \t "});
                }
                else if (words || !rng_.chance(0.15)) {
                    out += ' ';
                }
            }
            out += token;
        }
        return out;
    }

    std::string mutate(std::string text) {
        static const Tokens insertions = {
            "and", "or", "not",      "!",   "~", "(", ")",   "==", "eq", "!=", "<",  ">=", "+",      "-",
            "/",   ":",  "complete", "set", "1", "a", "../", "./", "/",  "&&", "||", ":X", "<flag>", "20240101T000000"};
        static const std::string characters = "()!~=<>+-*/%:._ aZ09&|T";
        const std::size_t rounds            = rng_.between(1, 3);
        for (std::size_t round = 0; round < rounds; ++round) {
            if (rng_.chance(0.5)) {
                Tokens tokens;
                std::istringstream words(text);
                for (std::string word; words >> word;) {
                    tokens.push_back(word);
                }
                if (tokens.empty()) {
                    tokens.push_back(rng_.pick(insertions));
                }
                const std::size_t i = rng_.below(tokens.size());
                switch (rng_.below(5)) {
                    case 0:
                        if (tokens.size() > 1) {
                            tokens.erase(tokens.begin() + static_cast<std::ptrdiff_t>(i));
                        }
                        break;
                    case 1:
                        tokens.insert(tokens.begin() + static_cast<std::ptrdiff_t>(i), rng_.pick(insertions));
                        break;
                    case 2:
                        std::swap(tokens[i], tokens[rng_.below(tokens.size())]);
                        break;
                    case 3:
                        tokens[i] = rng_.pick(insertions);
                        break;
                    default:
                        if (i + 1 < tokens.size()) {
                            tokens[i] += tokens[i + 1];
                            tokens.erase(tokens.begin() + static_cast<std::ptrdiff_t>(i + 1));
                        }
                }
                text = join(tokens);
            }
            else {
                const char c = characters[rng_.below(characters.size())];
                if (text.empty()) {
                    text.push_back(c);
                    continue;
                }
                const std::size_t i = rng_.below(text.size());
                switch (rng_.below(3)) {
                    case 0:
                        text.erase(i, 1);
                        break;
                    case 1:
                        text.insert(i, 1, c);
                        break;
                    default:
                        text[i] = c;
                }
            }
        }
        return text;
    }

private:
    Rng& rng_;
};

} // namespace

RandomSource::RandomSource(std::uint64_t seed, std::size_t count, std::vector<std::string> corpus)
    : seed_(seed),
      count_(count),
      corpus_(std::move(corpus)) {
}

std::optional<std::string> RandomSource::at(std::size_t index) const {
    Rng mixer(seed_ ^ (0xD1B54A32D192ED03ULL * (static_cast<std::uint64_t>(index) + 1)));
    Rng rng(mixer.next());
    Generator generator(rng);
    Tokens tokens;
    const double r = rng.unit();
    if (r < 0.04) {
        generator.deep_nesting(tokens);
    }
    else if (r < 0.08) {
        generator.long_chain(tokens);
    }
    else if (r < 0.23 && !corpus_.empty()) {
        return generator.mutate(rng.pick(corpus_));
    }
    else {
        generator.expression(tokens, 0);
    }
    return generator.join(tokens);
}

std::vector<std::string> load_corpus_expressions(const std::string& path) {
    std::ifstream in(path);
    if (!in.good()) {
        throw std::runtime_error("Cannot open corpus file: " + path);
    }
    const nlohmann::json corpus = nlohmann::json::parse(in);
    std::vector<std::string> expressions;
    for (const char* section : {"valid_expressions", "invalid_expressions"}) {
        for (const auto& entry : corpus.at(section)) {
            expressions.push_back(entry.at("expression").get<std::string>());
        }
    }
    return expressions;
}

//
// Forked runner
//

namespace {

constexpr int k_signal_exit_base = 128; ///< A child terminated by signal S exits with 128 + S.

///
/// @brief Progress of one child process, shared with the parent through anonymous shared memory.
///
struct SharedProgress
{
    std::atomic<std::uint64_t> current{0}; ///< Index of the input in progress.
    std::atomic<std::uint32_t> phase{0};   ///< 1 while the reference parses, 2 while the candidate parses.
    std::atomic<std::uint64_t> tested{0};  ///< Number of inputs parsed by both parsers.
};

extern "C" void on_fatal_signal(int signal_number) {
    _exit(k_signal_exit_base + signal_number);
}

void install_child_handlers() {
    static std::vector<char> alternate_stack(1U << 16U);
    stack_t stack{};
    stack.ss_sp    = alternate_stack.data();
    stack.ss_size  = alternate_stack.size();
    stack.ss_flags = 0;
    sigaltstack(&stack, nullptr);

    struct sigaction action{};
    action.sa_handler = on_fatal_signal;
    action.sa_flags   = SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (const int s : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL, SIGALRM}) {
        sigaction(s, &action, nullptr);
    }
}

void silence_output() {
    const int null_fd = open("/dev/null", O_WRONLY);
    if (null_fd >= 0) {
        dup2(null_fd, STDOUT_FILENO);
        dup2(null_fd, STDERR_FILENO);
        close(null_fd);
    }
}

void arm_timer(unsigned milliseconds) {
    itimerval timer{};
    timer.it_value.tv_sec  = static_cast<time_t>(milliseconds / 1000);
    timer.it_value.tv_usec = static_cast<suseconds_t>((milliseconds % 1000) * 1000);
    setitimer(ITIMER_REAL, &timer, nullptr);
}

void disarm_timer() {
    itimerval timer{};
    setitimer(ITIMER_REAL, &timer, nullptr);
}

//
// Wire format between child and parent: records of
//   u64 index, u8 count of outcomes (1 or 2), then per outcome: u8 kind and four length-prefixed strings.
//

void put_u64(std::string& out, std::uint64_t value) {
    out.append(reinterpret_cast<const char*>(&value), sizeof value);
}

void put_string(std::string& out, const std::string& text) {
    put_u64(out, text.size());
    out += text;
}

void put_outcome(std::string& out, const ParseOutcome& outcome) {
    out.push_back(static_cast<char>(outcome.kind));
    put_string(out, outcome.flat);
    put_string(out, outcome.bracketed);
    put_string(out, outcome.structure);
    put_string(out, outcome.detail);
}

void write_all(int fd, const std::string& data) {
    std::size_t done = 0;
    while (done < data.size()) {
        const ssize_t n = ::write(fd, data.data() + done, data.size() - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            _exit(2);
        }
        done += static_cast<std::size_t>(n);
    }
}

class Reader {
public:
    Reader(const std::string& data, std::size_t position)
        : data_(data),
          position_(position) {}

    bool u64(std::uint64_t& value) {
        if (data_.size() - position_ < sizeof value) {
            return false;
        }
        std::memcpy(&value, data_.data() + position_, sizeof value);
        position_ += sizeof value;
        return true;
    }
    bool u8(std::uint8_t& value) {
        if (position_ >= data_.size()) {
            return false;
        }
        value = static_cast<std::uint8_t>(data_[position_++]);
        return true;
    }
    bool string(std::string& text) {
        std::uint64_t size = 0;
        if (!u64(size) || data_.size() - position_ < size) {
            return false;
        }
        text.assign(data_, position_, size);
        position_ += size;
        return true;
    }
    bool outcome(ParseOutcome& outcome) {
        std::uint8_t kind = 0;
        if (!u8(kind)) {
            return false;
        }
        outcome.kind = static_cast<OutcomeKind>(kind);
        return string(outcome.flat) && string(outcome.bracketed) && string(outcome.structure) && string(outcome.detail);
    }
    std::size_t position() const { return position_; }

private:
    const std::string& data_;
    std::size_t position_;
};

///
/// @brief Parses the complete records at the start of @p buffer and removes them from it.
///
template <typename Handler>
void consume_records(std::string& buffer, Handler&& handler) {
    std::size_t consumed = 0;
    for (;;) {
        Reader reader(buffer, consumed);
        std::uint64_t index = 0;
        std::uint8_t count  = 0;
        ParseOutcome first;
        ParseOutcome second;
        if (!reader.u64(index) || !reader.u8(count) || !reader.outcome(first)) {
            break;
        }
        if (count == 2 && !reader.outcome(second)) {
            break;
        }
        consumed = reader.position();
        handler(static_cast<std::size_t>(index), count, std::move(first), std::move(second));
    }
    buffer.erase(0, consumed);
}

///
/// @brief Describes how a child process ended.
///
struct ChildEnd
{
    bool clean      = false;
    bool timed_out  = false;
    int signal      = 0;
    std::string why = {};
};

ChildEnd decode_status(int status) {
    ChildEnd end;
    if (WIFEXITED(status)) {
        const int code = WEXITSTATUS(status);
        if (code == 0) {
            end.clean = true;
        }
        else if (code > k_signal_exit_base && code < k_signal_exit_base + 64) {
            end.signal    = code - k_signal_exit_base;
            end.timed_out = end.signal == SIGALRM;
            end.why       = std::string("signal ") + std::to_string(end.signal) + " (" + strsignal(end.signal) + ")";
        }
        else {
            end.why = "exit code " + std::to_string(code);
        }
    }
    else if (WIFSIGNALED(status)) {
        end.signal    = WTERMSIG(status);
        end.timed_out = end.signal == SIGALRM;
        end.why       = std::string("signal ") + std::to_string(end.signal) + " (" + strsignal(end.signal) + ")";
    }
    return end;
}

pid_t wait_for(pid_t pid, int& status) {
    for (;;) {
        const pid_t r = waitpid(pid, &status, 0);
        if (r >= 0 || errno != EINTR) {
            return r;
        }
    }
}

///
/// @brief Runs one parser on one input in its own child process.
///
ParseOutcome run_alone(const std::string& input, const ParseFunction& parse, unsigned timeout_ms, bool silence) {
    int fds[2];
    if (pipe(fds) != 0) {
        throw std::runtime_error("run_differential: pipe() failed");
    }
    std::cout.flush();
    std::cerr.flush();
    const pid_t pid = fork();
    if (pid < 0) {
        throw std::runtime_error("run_differential: fork() failed");
    }
    if (pid == 0) {
        close(fds[0]);
        if (silence) {
            silence_output();
        }
        install_child_handlers();
        arm_timer(timeout_ms);
        const ParseOutcome outcome = parse(input);
        disarm_timer();
        std::string record;
        put_u64(record, 0);
        record.push_back(1);
        put_outcome(record, outcome);
        write_all(fds[1], record);
        _exit(0);
    }
    close(fds[1]);
    std::string buffer;
    char chunk[65536];
    for (;;) {
        const ssize_t n = read(fds[0], chunk, sizeof chunk);
        if (n > 0) {
            buffer.append(chunk, static_cast<std::size_t>(n));
        }
        else if (n == 0 || errno != EINTR) {
            break;
        }
    }
    close(fds[0]);
    int status = 0;
    wait_for(pid, status);
    const ChildEnd end = decode_status(status);

    ParseOutcome result;
    bool received = false;
    consume_records(buffer, [&](std::size_t, std::uint8_t, ParseOutcome&& first, ParseOutcome&&) {
        result   = std::move(first);
        received = true;
    });
    if (end.clean && received) {
        return result;
    }
    result        = ParseOutcome{};
    result.kind   = end.timed_out ? OutcomeKind::TimedOut : OutcomeKind::Crashed;
    result.detail = end.timed_out ? "no result after " + std::to_string(timeout_ms) + " ms" : end.why;
    return result;
}

///
/// @brief Body of a child process parsing the indices [begin, end).
///
[[noreturn]] void run_batch_child(const InputSource& source,
                                  std::size_t begin,
                                  std::size_t end,
                                  const RunOptions& options,
                                  SharedProgress* progress,
                                  int fd) {
    if (options.silence_children) {
        silence_output();
    }
    install_child_handlers();
    std::string record;
    for (std::size_t index = begin; index < end; ++index) {
        const std::optional<std::string> input = source.at(index);
        if (!input) {
            continue;
        }
        progress->current.store(index);
        progress->phase.store(1);
        arm_timer(options.timeout_ms);
        const ParseOutcome v1 = options.reference(*input);
        progress->phase.store(2);
        arm_timer(options.timeout_ms);
        const ParseOutcome v2 = options.candidate(*input);
        disarm_timer();
        progress->phase.store(0);
        progress->tested.fetch_add(1);
        if (options.report_all || options.classifier(*input, v1, v2).verdict != Verdict::Agree) {
            record.clear();
            put_u64(record, index);
            record.push_back(2);
            put_outcome(record, v1);
            put_outcome(record, v2);
            write_all(fd, record);
        }
    }
    _exit(0);
}

///
/// @brief One running batch child.
///
struct Worker
{
    pid_t pid = -1;
    int fd    = -1;
    std::size_t begin{0};
    std::size_t end{0};
    SharedProgress* progress{nullptr};
    std::string buffer;
};

} // namespace

RunSummary run_differential(const InputSource& source,
                            const RunOptions& options,
                            const std::function<void(const Difference&)>& on_difference) {
    RunSummary summary;
    const std::size_t jobs  = std::max<std::size_t>(1, options.jobs);
    const std::size_t batch = std::max<std::size_t>(1, options.batch_size);

    auto keep_shortest = [](std::map<std::string, Difference>& map, const std::string& key, const Difference& d) {
        auto found = map.find(key);
        if (found == map.end()) {
            map.emplace(key, d);
        }
        else if (d.input.size() < found->second.input.size() ||
                 (d.input.size() == found->second.input.size() && d.input < found->second.input)) {
            found->second = d;
        }
    };

    auto record = [&](Difference&& difference) {
        difference.cause          = difference_cause(difference.v1, difference.v2);
        difference.classification = options.classifier(difference.input, difference.v1, difference.v2);
        if (!difference.cause.empty()) {
            ++summary.differences;
            ++summary.count_by_cause[difference.cause];
            keep_shortest(summary.shortest_by_cause, difference.cause, difference);
        }
        const Classification& c = difference.classification;
        if (c.verdict != Verdict::Agree) {
            ++summary.count_by_label[c.label];
            keep_shortest(summary.shortest_by_label, c.label, difference);
            if (c.verdict == Verdict::Unexplained || c.verdict == Verdict::MissingDeviation) {
                ++summary.failures;
            }
        }
        if (on_difference) {
            on_difference(difference);
        }
    };

    // Shared progress blocks, one per worker slot.
    const std::size_t shared_size = sizeof(SharedProgress) * jobs;
    void* shared                  = mmap(nullptr, shared_size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    if (shared == MAP_FAILED) {
        throw std::runtime_error("run_differential: mmap() failed");
    }
    auto* slots = static_cast<SharedProgress*>(shared);
    for (std::size_t i = 0; i < jobs; ++i) {
        new (&slots[i]) SharedProgress();
    }
    std::vector<bool> slot_busy(jobs, false);

    std::deque<std::pair<std::size_t, std::size_t>> pending;
    for (std::size_t begin = 0; begin < source.size(); begin += batch) {
        pending.emplace_back(begin, std::min(source.size(), begin + batch));
    }

    std::vector<Worker> workers;
    auto launch = [&](std::size_t begin, std::size_t end) {
        std::size_t slot = 0;
        while (slot_busy[slot]) {
            ++slot;
        }
        SharedProgress* progress = &slots[slot];
        progress->current.store(begin);
        progress->phase.store(0);
        progress->tested.store(0);

        int fds[2];
        if (pipe(fds) != 0) {
            throw std::runtime_error("run_differential: pipe() failed");
        }
        std::cout.flush();
        std::cerr.flush();
        const pid_t pid = fork();
        if (pid < 0) {
            throw std::runtime_error("run_differential: fork() failed");
        }
        if (pid == 0) {
            close(fds[0]);
            for (const auto& other : workers) {
                close(other.fd);
            }
            run_batch_child(source, begin, end, options, progress, fds[1]);
        }
        close(fds[1]);
        slot_busy[slot] = true;
        Worker worker;
        worker.pid      = pid;
        worker.fd       = fds[0];
        worker.begin    = begin;
        worker.end      = end;
        worker.progress = progress;
        workers.push_back(std::move(worker));
    };

    auto handle_records = [&](Worker& worker) {
        consume_records(worker.buffer, [&](std::size_t index, std::uint8_t, ParseOutcome&& v1, ParseOutcome&& v2) {
            Difference difference;
            difference.index = index;
            difference.input = source.at(index).value_or("");
            difference.v1    = std::move(v1);
            difference.v2    = std::move(v2);
            record(std::move(difference));
        });
    };

    auto finish = [&](Worker& worker) {
        int status = 0;
        wait_for(worker.pid, status);
        handle_records(worker);
        close(worker.fd);
        slot_busy[static_cast<std::size_t>(worker.progress - slots)] = false;
        summary.tested += worker.progress->tested.load();

        const ChildEnd end = decode_status(status);
        if (end.clean) {
            return;
        }

        // Isolate the input in progress: re-run each parser alone, each in its own child.
        const std::size_t index   = worker.progress->current.load();
        const std::uint32_t phase = worker.progress->phase.load();
        const std::string input   = source.at(index).value_or("");
        Difference difference;
        difference.index = index;
        difference.input = input;
        difference.v1    = run_alone(input, options.reference, options.timeout_ms, options.silence_children);
        difference.v2    = run_alone(input, options.candidate, options.timeout_ms, options.silence_children);
        if (difference_cause(difference.v1, difference.v2).empty() ||
            (difference.v1.kind != OutcomeKind::Crashed && difference.v1.kind != OutcomeKind::TimedOut &&
             difference.v2.kind != OutcomeKind::Crashed && difference.v2.kind != OutcomeKind::TimedOut)) {
            // Not reproduced alone: attribute the failure to the parser in progress in the batch.
            ParseOutcome& culprit = phase == 2 ? difference.v2 : difference.v1;
            culprit               = ParseOutcome{};
            culprit.kind          = end.timed_out ? OutcomeKind::TimedOut : OutcomeKind::Crashed;
            culprit.detail        = end.why + " within a batch, not reproduced alone";
        }
        ++summary.tested;
        record(std::move(difference));

        if (index + 1 < worker.end) {
            pending.emplace_front(index + 1, worker.end);
        }
    };

    auto last_report = std::chrono::steady_clock::now();
    while (!pending.empty() || !workers.empty()) {
        while (workers.size() < jobs && !pending.empty()) {
            const auto range = pending.front();
            pending.pop_front();
            launch(range.first, range.second);
        }

        std::vector<pollfd> fds;
        fds.reserve(workers.size());
        for (const auto& worker : workers) {
            fds.push_back(pollfd{worker.fd, POLLIN, 0});
        }
        const int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), 1000);
        if (ready < 0 && errno != EINTR) {
            throw std::runtime_error("run_differential: poll() failed");
        }

        std::vector<std::size_t> done;
        for (std::size_t i = 0; i < fds.size(); ++i) {
            if ((fds[i].revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
                continue;
            }
            char chunk[65536];
            const ssize_t n = read(workers[i].fd, chunk, sizeof chunk);
            if (n > 0) {
                workers[i].buffer.append(chunk, static_cast<std::size_t>(n));
                handle_records(workers[i]);
            }
            else if (n == 0 || errno != EINTR) {
                done.push_back(i);
            }
        }
        for (auto it = done.rbegin(); it != done.rend(); ++it) {
            Worker worker = std::move(workers[*it]);
            workers.erase(workers.begin() + static_cast<std::ptrdiff_t>(*it));
            finish(worker);
        }

        if (!options.progress_tag.empty()) {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_report > std::chrono::seconds(10)) {
                last_report        = now;
                std::size_t active = 0;
                for (const auto& worker : workers) {
                    active += worker.progress->tested.load();
                }
                std::cerr << options.progress_tag << ": tested " << summary.tested + active << ", differences "
                          << summary.differences << ", batches pending " << pending.size() << std::endl;
            }
        }
    }

    munmap(shared, shared_size);
    return summary;
}

//
// Reporting
//

std::string tsv_header() {
    return "verdict\tlabel\tcause\tindex\tinput\tv1_outcome\tv1_flat\tv1_bracketed\tv1_structure\tv1_detail\tv2_"
           "outcome\tv2_flat\tv2_"
           "bracketed\tv2_structure\tv2_detail";
}

std::string to_tsv(const Difference& difference) {
    std::ostringstream out;
    out << to_string(difference.classification.verdict) << '\t' << escape(difference.classification.label) << '\t'
        << escape(difference.cause) << '\t' << difference.index << '\t' << escape(difference.input);
    for (const ParseOutcome* outcome : {&difference.v1, &difference.v2}) {
        out << '\t' << to_string(outcome->kind) << '\t' << escape(outcome->flat) << '\t' << escape(outcome->bracketed)
            << '\t' << escape(outcome->structure) << '\t' << escape(outcome->detail);
    }
    return out.str();
}

std::string describe(const Difference& difference) {
    std::ostringstream out;
    out << "  input: '" << escape(difference.input) << "'";
    if (!difference.classification.label.empty()) {
        out << "  [" << difference.classification.label << "]";
    }
    out << "\n";
    for (const auto& [label, outcome] : {std::make_pair("V1", &difference.v1), std::make_pair("V2", &difference.v2)}) {
        out << "    " << label << ": " << to_string(outcome->kind);
        if (outcome->kind == OutcomeKind::Accepted) {
            out << "  " << escape(outcome->bracketed) << "  " << outcome->structure;
        }
        if (!outcome->detail.empty()) {
            out << "  (" << escape(outcome->detail.substr(0, 160)) << ")";
        }
        out << "\n";
    }
    return out.str();
}

} // namespace ecf::test::expressions
