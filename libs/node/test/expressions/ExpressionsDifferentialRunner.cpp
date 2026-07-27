// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

///
/// @brief Large configurable differential run of the V1 and V2 expression parsers (T1 and T2).
///
/// The executable compares V1 (the reference) and V2 on:
///
///   - every token sequence up to --max-length tokens over the alphabet (T1);
///   - --count weighted grammar-based random expressions and corpus mutations, from --seed (T2).
///
/// The inputs are parsed in forked child processes (--jobs at once); crashes and timeouts are
/// isolated and reported as outcomes. The differences are written to --output as TSV, and a summary
/// by cause, with the shortest example of each cause, is printed at the end.
///
/// Each input is classified against the deviations required by expression_spec.rst (see
/// ExpressionsQuirks.hpp): an expected deviation or an open question does not fail; an unexplained
/// difference, or a missing required difference, does.
///
/// The exit code is 0 without failure, 1 with failures, and 2 on a usage error.
///

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "ExpressionsDifferential.hpp"
#include "ExpressionsQuirks.hpp"

using namespace ecf::test::expressions;

namespace {

///
/// @brief Holds the command-line options.
///
struct Options
{
    std::size_t max_length = 3;
    std::vector<std::string> alphabet;
    std::uint64_t seed     = 20261202;
    std::size_t count      = 100000;
    std::size_t jobs       = 4;
    std::size_t batch_size = 5000;
    unsigned timeout_ms    = 10000;
    std::string corpus;
    std::string output;
    std::string inputs;
    bool print_all = false;
    bool plain     = false;
};

void usage(std::ostream& out) {
    out << "Usage: p_expressions_differential [options]\n"
           "\n"
           "Options:\n"
           "  --max-length N    maximum token count of the enumeration; 0 disables it (default 3)\n"
           "  --alphabet LIST   tokens of the enumeration, separated by single spaces\n"
           "                    (default: the built-in alphabet)\n"
           "  --seed S          seed of the random generation (default 20261202)\n"
           "  --count N         number of random inputs; 0 disables them (default 100000)\n"
           "  --corpus FILE     corpus.json whose expressions are mutated (default: none)\n"
           "  --jobs N          concurrent child processes (default 4)\n"
           "  --batch-size N    inputs per child process (default 5000)\n"
           "  --timeout-ms N    per-input, per-parser timeout (default 10000)\n"
           "  --inputs FILE     also compare the inputs of FILE, one per line, with escape() escapes\n"
           "  --output FILE     write every reported input as TSV to FILE\n"
           "  --print-all       report every input, including those that agree\n"
           "  --plain           count every difference as unexplained, ignoring the expected deviations\n"
           "  --help            print this text\n";
}

std::vector<std::string> split_tokens(const std::string& text) {
    std::vector<std::string> tokens;
    std::istringstream in(text);
    for (std::string token; in >> token;) {
        tokens.push_back(token);
    }
    return tokens;
}

Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help") {
            usage(std::cout);
            std::exit(0);
        }
        if (arg == "--print-all") {
            options.print_all = true;
            continue;
        }
        if (arg == "--plain") {
            options.plain = true;
            continue;
        }
        if (i + 1 >= argc) {
            throw std::invalid_argument("missing value for " + arg);
        }
        const std::string value = argv[++i];
        if (arg == "--max-length") {
            options.max_length = std::stoul(value);
        }
        else if (arg == "--alphabet") {
            options.alphabet = split_tokens(value);
        }
        else if (arg == "--seed") {
            options.seed = std::stoull(value);
        }
        else if (arg == "--count") {
            options.count = std::stoul(value);
        }
        else if (arg == "--corpus") {
            options.corpus = value;
        }
        else if (arg == "--jobs") {
            options.jobs = std::stoul(value);
        }
        else if (arg == "--batch-size") {
            options.batch_size = std::stoul(value);
        }
        else if (arg == "--timeout-ms") {
            options.timeout_ms = static_cast<unsigned>(std::stoul(value));
        }
        else if (arg == "--inputs") {
            options.inputs = value;
        }
        else if (arg == "--output") {
            options.output = value;
        }
        else {
            throw std::invalid_argument("unknown option " + arg);
        }
    }
    if (options.alphabet.empty()) {
        options.alphabet = default_alphabet();
    }
    return options;
}

///
/// @brief Prints the summary of one run: tested inputs, differences, failures, and each label with an example.
///
void print_summary(const std::string& title, const RunSummary& summary, double seconds) {
    std::cout << "\n== " << title << ": " << summary.tested << " input(s) tested, " << summary.differences
              << " difference(s), " << summary.failures << " failure(s), " << std::fixed << std::setprecision(1)
              << seconds << " s\n";
    std::cout << "\nDifferences by cause:\n";
    for (const auto& [cause, count] : summary.count_by_cause) {
        std::cout << "  " << cause << ": " << count << "\n";
    }
    std::cout << "\nInputs by label:\n";
    for (const auto& [label, count] : summary.count_by_label) {
        std::cout << "\n" << label << ": " << count << "\n" << describe(summary.shortest_by_label.at(label));
    }
}

std::vector<std::string> read_inputs(const std::string& path) {
    std::ifstream in(path);
    if (!in.good()) {
        throw std::runtime_error("cannot read " + path);
    }
    std::vector<std::string> inputs;
    for (std::string line; std::getline(in, line);) {
        inputs.push_back(unescape(line));
    }
    return inputs;
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    try {
        options = parse_options(argc, argv);
    }
    catch (const std::exception& e) {
        std::cerr << "p_expressions_differential: " << e.what() << "\n\n";
        usage(std::cerr);
        return 2;
    }

    std::unique_ptr<std::ofstream> tsv;
    if (!options.output.empty()) {
        tsv = std::make_unique<std::ofstream>(options.output);
        if (!tsv->good()) {
            std::cerr << "p_expressions_differential: cannot write " << options.output << "\n";
            return 2;
        }
        *tsv << "source\t" << tsv_header() << "\n";
    }

    RunOptions run;
    run.jobs       = options.jobs;
    run.batch_size = options.batch_size;
    run.timeout_ms = options.timeout_ms;
    run.report_all = options.print_all;
    run.classifier = options.plain ? Classifier(classify_plainly) : Classifier(classify_against_specification);

    std::size_t failures = 0;
    auto execute         = [&](const std::string& title, const InputSource& source) {
        std::cout << "== " << title << ": " << source.size() << " index(es)" << std::endl;
        run.progress_tag                            = title;
        const auto start                            = std::chrono::steady_clock::now();
        const auto result                           = run_differential(source, run, [&](const Difference& difference) {
            if (tsv) {
                *tsv << title << '\t' << to_tsv(difference) << '\n';
            }
            if (options.print_all) {
                std::cout << title << '\t' << to_tsv(difference) << '\n';
            }
        });
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        print_summary(title, result, elapsed.count());
        failures += result.failures;
    };

    try {
        if (!options.inputs.empty()) {
            execute("inputs", ListSource(read_inputs(options.inputs)));
        }
        if (options.max_length > 0) {
            execute("enumeration", EnumerationSource(options.alphabet, options.max_length));
        }
        if (options.count > 0) {
            std::vector<std::string> corpus;
            if (!options.corpus.empty()) {
                corpus = load_corpus_expressions(options.corpus);
            }
            execute("random", RandomSource(options.seed, options.count, corpus));
        }
    }
    catch (const std::exception& e) {
        std::cerr << "p_expressions_differential: " << e.what() << "\n";
        return 2;
    }

    std::cout << "\n== total: " << failures << " failure(s)" << std::endl;
    return failures == 0 ? 0 : 1;
}
