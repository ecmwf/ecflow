// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "PersistHelper.hpp"
#include "ecflow/core/Ecf.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/NodeAlgorithms.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

std::vector<std::string> defs_with_expected_warnings() {
    return {"limit/limit3.def"};
}

ECF_TEST_SUITE(U_Parser)

ECF_TEST_SUITE(T_Parser)

std::vector<fs::path> list_test_data_files(const std::string& base_directory, const std::string& extn = ".def") {
    auto full_path = fs::absolute(base_directory);
    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(full_path)) {
        if (fs::is_regular_file(entry) && entry.path().extension() == extn) {
            files.push_back(entry.path());
        }
    }
    return files;
}

///
/// @brief Collects the paths of the nodes declared in the given definition file.
///
/// @details The statements are extracted the same way the parser handles them, that is by
/// discarding the comment at the end of a line and splitting the line at ';', so that nodes
/// sharing a line with other statements are taken into account. Only suites, families and tasks
/// are considered, since their path can be reconstructed from the enclosing declarations alone.
///
/// @param[in] path Path to an existing definition file
/// @return The paths of the declared nodes, in order of appearance
///
std::vector<std::string> declared_node_paths(const std::string& path) {
    std::vector<std::string> paths;
    std::vector<std::string> ancestors;

    auto current_path = [&ancestors](const std::string& name) {
        std::string result;
        for (const auto& ancestor : ancestors) {
            result += "/" + ancestor;
        }
        return result + "/" + name;
    };

    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        auto comment = line.find('#');
        if (comment != std::string::npos) {
            line = line.substr(0, comment);
        }

        std::vector<std::string> statements;
        ecf::algorithm::split_at(statements, line, ";");
        for (const auto& statement : statements) {
            std::vector<std::string> tokens;
            ecf::algorithm::split_at(tokens, statement);
            if (tokens.empty()) {
                continue;
            }

            if (tokens[0] == "endsuite" || tokens[0] == "endfamily") {
                if (!ancestors.empty()) {
                    ancestors.pop_back();
                }
            }
            else if (tokens.size() >= 2 && (tokens[0] == "suite" || tokens[0] == "family")) {
                paths.push_back(current_path(tokens[1]));
                ancestors.push_back(tokens[1]);
            }
            else if (tokens.size() >= 2 && tokens[0] == "task") {
                paths.push_back(current_path(tokens[1]));
            }
        }
    }

    return paths;
}

void test_defs(const std::string& directory, bool pass) {
    auto full_path = fs::absolute(directory);

    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));
    DebugEquality debug_equality; // only has effect in DEBUG build

    // std::cout << "\nIn directory: " << full_path.directory_string() << "\n\n";

    auto def_files = list_test_data_files(full_path.string(), ".def");
    for (const auto& relPath : def_files) {
        // std::cout << "......Parsing file " << relPath.string() << "\n";

        Defs defs;
        DefsStructureParser parser(&defs, relPath.string());

        std::string errorMsg, warningMsg;
        bool parsedOk = parser.doParse(errorMsg, warningMsg);
        if (pass) {
            // Test expected to pass
            ECF_CHECKM(parsedOk, {"Failed to parse file ", relPath, "\n", errorMsg});

            if (parsedOk) {
                // Check triggers and limits
                std::string err_msg, warn_msg;
                defs.check(err_msg, warn_msg);
                ECF_CHECKM(err_msg.empty(), {"Expected no errors but found:", err_msg, "File: ", relPath.string()});

                // expect warnings for some file:
                bool ignore = false;
                for (auto path : defs_with_expected_warnings()) {
                    if (relPath.string().find(path) != std::string::npos) {
                        ignore = true;
                        break;
                    }
                }
                if (!ignore) {
                    ECF_CHECKM(warn_msg.empty(),
                               {"Expected no warnings but found:", warn_msg, "File: ", relPath.string()});
                }

                // Write parsed file to a temporary file on disk, and reload, then compare defs, should be the same
                PersistHelper helper;
                ECF_CHECKM(helper.test_persist_and_reload(defs, parser.get_file_type()),
                           {relPath.string(), " ", helper.errorMsg()});
                ECF_CHECKM(helper.test_cereal_checkpt_and_reload(defs), {relPath.string(), " ", helper.errorMsg()});

                // test copy constructor
                Defs copy_of_defs = Defs(defs);
                ECF_CHECKM(copy_of_defs == defs, {"Error copy constructor failed ", relPath});

                // Test parse by string is same as parsing by file:
                {
                    std::string contents;
                    ECF_CHECKM(File::open(relPath.string(), contents), {"Error could not open file ", relPath});
                    // cout << "parsing file " << relPath << " by string\n";

                    Defs defs2;
                    std::string errorMsg2, warningMsg2;
                    ECF_CHECKM(defs2.restore_from_string(contents, errorMsg2, warningMsg2),
                               {"restore from string failed for file ", relPath, "\n", errorMsg2});
                    ECF_CHECKM(defs2 == defs, {"Parse by string != parse by filename for file:\n", relPath});
                }

                // Make sure every declared node is present, since a statement silently dropped
                // by the parser would otherwise go unnoticed
                for (const auto& node_path : declared_node_paths(relPath.string())) {
                    ECF_CHECKM(defs.findAbsNode(node_path),
                               {"Node ", node_path, " is declared in ", relPath.string(), " but was not parsed"});
                }

                // Make sure all nodes can be found
                auto all_nodes = ecf::get_all_nodes(defs);
                for (auto node : all_nodes) {
                    node_ptr found_node = defs.findAbsNode(node->absNodePath());
                    ECF_CHECKM(found_node.get(), {"Could not find node ", node->debugNodePath()});
                    ECF_CHECKM(
                        found_node.get() == node,
                        {" Expected to find ", node->debugNodePath(), " but found ", found_node->debugNodePath()});
                }
            }
        }
        else {
            // test expected to fail
            if (parsedOk) {
                // Check triggers and limits
                std::string err_msg, warn_msg;
                defs.check(err_msg, warn_msg);
                ECF_CHECKM(!err_msg.empty() || !warn_msg.empty(),
                           {"Expected problems with trigger/limits but found none for file", relPath, "\n"});
            }
            else {
                ECF_CHECKM(!parsedOk, {"Parse expected to fail for ", relPath, "\n", errorMsg});
            }
        }
    }
}

///
/// @brief Verifies that good definitions parse, pass validation without unexpected warnings, retain all declared
///        suites, families and tasks, and survive persistence, copying and parsing from a string.
///
ECF_TEST_CASE(test_parsing_for_good_defs) {
    std::string path = File::test_data("libs/node/test/parser/data/good_defs", "parser");

    // All the defs in this directory are expected to pass
    test_defs(path, true);
}

///
/// @brief Verifies that each bad definition file either fails to parse or is reported with errors or warnings by the
///        check of its triggers and limits.
///
ECF_TEST_CASE(test_parsing_for_bad_defs) {
    std::string path = File::test_data("libs/node/test/parser/data/bad_defs", "parser");

    // All the defs in this directory are expected to fail
    test_defs(path, false);
}

///
/// @brief Verifies that good definitions with state parse, pass validation without warnings, retain their declared
///        nodes and survive persistence, copying and parsing from a string.
///
ECF_TEST_CASE(test_parsing_for_good_defs_state) {
    std::string path = File::test_data("libs/node/test/parser/data/good_defs_state", "parser");

    // All the defs in this directory are expected to pass
    test_defs(path, true);
}

void test_node_defs(const std::string& directory, bool pass) {
    auto full_path = fs::absolute(directory);

    ECF_CHECK(fs::exists(full_path));
    ECF_CHECK(fs::is_directory(full_path));

    // std::cout << "\nIn directory: " << full_path.directory_string() << "\n\n";
    fs::directory_iterator end_iter;
    for (fs::directory_iterator dir_itr(full_path); dir_itr != end_iter; ++dir_itr) {
        try {
            fs::path relPath(directory + "/" + dir_itr->path().filename().string());

            // recurse down directories
            if (fs::is_directory(dir_itr->status())) {
                test_node_defs(relPath.string(), pass);
                continue;
            }

            // std::cout << "......Parsing file " << relPath.string() << "\n";
            std::string file_contents;
            if (!ecf::File::open(relPath.string(), file_contents)) {
                std::cout << "......Could not open file" << relPath.string() << "\n";
                continue;
            }

            // Parse string as a standalone node.
            DefsStructureParser parser(file_contents);
            std::string errorMsg, warningMsg;
            bool parsedOk = parser.doParse(errorMsg, warningMsg);
            if (pass) {
                // Test expected to pass
                ECF_CHECKM(parsedOk, {"Failed to parse file ", relPath, "\n", errorMsg});
                ECF_CHECKM(parser.the_node_ptr(), {"Failed to parse file ", relPath, "\n", errorMsg});
                // PrintStyle print_style(PrintStyle::MIGRATE);
                // parser.the_node_ptr()->print(cout);
            }
            else {
                // test expected to fail
                // std::cout << errorMsg << "\n";
                ECF_CHECKM(!parser.the_node_ptr(), {"Parse expected to fail for ", relPath, "\n", errorMsg});
            }
        }
        catch (const std::exception& ex) {
            std::cout << dir_itr->path().filename() << " " << ex.what() << std::endl;
        }
    }
}

///
/// @brief Verifies that an unknown statement in the text of a node is only a warning by default, but an error without a
///        resulting node in the DEFS style.
///
ECF_TEST_CASE(test_parsing_node_with_unknown_statement) {
    for (const std::string content : {"task t\n  unknown x\n  label l ''\n",
                                      "unknown x\ntask t\n",
                                      "family f\n  task t\n  unknown x\n  task u\nendfamily\n",
                                      "suite s\n  task t\n    extern /a/b\nendsuite\n",
                                      "suite s\nendsuite\nunknown x\n"}) {
        ECF_TEST_CONTEXT("Definition:\n" << content) {
            std::string error;
            std::string warning;

            DefsStructureParser tolerant(content);
            ECF_CHECKM(tolerant.doParse(error, warning), error);
            ECF_CHECK(tolerant.parsed_every_line());
            ECF_CHECK(tolerant.the_node_ptr());
            ECF_CHECKM(warning.find("Unexpected keyword") != std::string::npos, warning);

            DefsStructureParser strict(content, PrintStyle::DEFS);
            ECF_CHECK(!strict.doParse(error, warning));
            ECF_CHECK(!strict.parsed_every_line());
            ECF_CHECK(!strict.the_node_ptr());
            ECF_CHECKM(error.find("Unexpected keyword") != std::string::npos, error);
        }
    }

    for (const std::string content : {"task t\n",
                                      "family f\n;\n  task t\n  ;; # note\n;# note\nendfamily\n",
                                      "# note\n\nextern /a/b\nfamily f\n  task t # note\nendfamily\n"}) {
        ECF_TEST_CONTEXT("Definition:\n" << content) {
            std::string error;
            std::string warning;
            DefsStructureParser strict(content, PrintStyle::DEFS);
            ECF_CHECKM(strict.doParse(error, warning), error);
            ECF_CHECK(strict.parsed_every_line());
            ECF_CHECK(strict.the_node_ptr());
        }
    }
}

///
/// @brief Verifies that the text of a node is refused in the DEFS style when it holds more than one top-level node,
///        while the tolerant parse keeps the last one.
///
ECF_TEST_CASE(test_parsing_node_expects_only_one_node) {
    for (const std::string content : {"task a\ntask b\n",
                                      "task a; task b\n",
                                      "task a\nendtask\ntask b\n",
                                      "family f\nendfamily\nfamily b\nendfamily\n",
                                      "task a\nfamily b\nendfamily\n",
                                      "family f\n  task a\nendfamily\ntask b\n",
                                      "suite s\nendsuite\nsuite b\nendsuite\n"}) {
        ECF_TEST_CONTEXT("Definition:\n" << content) {
            std::string error;
            std::string warning;
            DefsStructureParser parser(content, PrintStyle::DEFS);
            ECF_CHECK(!parser.doParse(error, warning));
            ECF_CHECK(!parser.the_node_ptr());
            ECF_CHECKM(error.find("Only one node is expected") != std::string::npos, error);
        }
    }

    // The tolerant parse keeps the last node
    std::string error;
    std::string warning;
    DefsStructureParser tolerant("task a\ntask b\n");
    ECF_CHECKM(tolerant.doParse(error, warning), error);
    ECF_REQUIRE(tolerant.the_node_ptr());
    ECF_CHECK_EQUAL(tolerant.the_node_ptr()->name(), "b");
}

///
/// @brief Verifies that semicolons, comments and quotes produce the same family definition or cause both parses to
///        fail, whether the family is parsed alone or within a suite.
///
ECF_TEST_CASE(test_parsing_node_with_separators_as_in_a_definition_file) {
    auto text_of = [](const node_ptr& node) {
        return ecf::as_string(dynamic_cast<const Family&>(*node), PrintStyle::DEFS);
    };
    // Each result is empty when the parse fails
    auto parse_node = [&text_of](const std::string& content) {
        std::string error;
        std::string warning;
        DefsStructureParser parser(content, PrintStyle::DEFS);
        return parser.doParse(error, warning) ? text_of(parser.the_node_ptr()) : "";
    };
    auto parse_definition = [&text_of](const std::string& content) {
        std::string error;
        std::string warning;
        Defs defs;
        DefsStructureParser parser(&defs, content, true);
        return parser.doParse(error, warning) ? text_of(defs.findAbsNode("/s/f")) : "";
    };

    using lines_t = std::vector<std::pair<std::string, std::string>>;
    for (const auto& [lines, expected] :
         lines_t{{"task t;", "task t\n"},
                 {"task t; # it's a note; with more", "task t\n"},
                 {";\n;;\n ; # note\ntask t", "task t\n"},
                 {"family g;\n task t;\n endfamily; ", "family g\n"},
                 {"task t; label l 'x'; ", "label l \"x\"\n"},
                 {"task a; task t; edit V 'x'; trigger a == complete", "trigger a == complete\n"},
                 {"task a\n task t\n trigger a == complete \\;\n\n edit V 'x'", "trigger a == complete\n"},
                 {"task t\n edit V a;", "edit V 'a'\n"},
                 {"task t\n edit V a;b;", "edit V 'a;b;'\n"},
                 {"task t\n edit V a;b;# note", "edit V 'a;b;'\n"},
                 {"task t\n edit V a=\"1\";b=\"2\";", "edit V 'a=\"1\";b=\"2\";'\n"},
                 {"task t\n edit V 'x;y'", "edit V 'x;y'\n"},
                 {"task t\n edit V 'x'; edit W 'y';", "edit W 'y'\n"},
                 {"task t\n edit V 'x';# it's", "edit V 'x'\n"},
                 {"task t\n label l \"x;y\"", "label l \"x;y\"\n"},
                 {"task t\n repeat enumerated V \"a\" \"b\";# it's", "repeat enumerated V \"a\" \"b\"\n"},
                 {"task t # note\n meter m 0 10 5 # percent done", "meter m 0 10 5\n"},
                 {"task t\n limit L 5 # note", "limit L 5\n"},
                 {"task t\n repeat integer N 0 10 # note", "repeat integer N 0 10\n"},
                 {"task t\n queue q a b # note", "queue q a b\n"},
                 {"task t\n label l 'x' # it's", "label l \"x\"\n"},
                 {"task t\n event e # set", "event e\n"},
                 {"task t # state:aborted\n edit V 'x' # note", "edit V 'x'\n"},
                 {"task t; unknown x", ""},
                 {"task t\n edit V ;", ""}}) {
        ECF_TEST_CONTEXT("Lines:\n" << lines) {
            const auto node = parse_node("family f\n " + lines + "\nendfamily;\n");
            ECF_CHECK_EQUAL(node, parse_definition("suite s\nfamily f\n " + lines + "\nendfamily;\nendsuite\n"));
            ECF_CHECKM(expected.empty() ? node.empty() : node.find(expected) != std::string::npos, node);
        }
    }
}

///
/// @brief Verifies that parsed_every_line distinguishes a line that cannot be parsed from a trigger that parses but
///        refers to a missing node.
///
ECF_TEST_CASE(test_parsing_tells_an_invalid_line_from_a_failed_check) {
    auto parse = [](const std::string& statement) {
        Defs defs;
        DefsStructureParser parser(&defs, "suite s\n  task t\n    " + statement + "\nendsuite\n", false);
        std::string error;
        std::string warning;
        const bool parsed = parser.doParse(error, warning);
        return std::make_pair(parsed, parser.parsed_every_line());
    };

    ECF_CHECK(parse("label l ''") == std::make_pair(true, true));
    ECF_CHECK(parse("trigger /a/b == complete") == std::make_pair(false, true));
    ECF_CHECK(parse("unknown x") == std::make_pair(false, false));
}

///
/// @brief Verifies that each file of the good node definitions parses as a standalone node.
///
ECF_TEST_CASE(test_parsing_node) {
    std::string path = File::test_data("libs/node/test/parser/data/good_node_defs", "parser");

    // All the defs in this directory are expected to pass
    test_node_defs(path, true);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
