// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stack>
#include <string>
#include <unordered_map>
#include <vector>

#include "ecflow/core/File_r.hpp"
#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/node/NodeFwd.hpp"
#include "ecflow/node/parser/DefsParser.hpp"

class Parser;

// This class is used get a line of defs format from a defs string
class DefsString {
public:
    DefsString() = default;

    ///
    /// @brief Splits a definition into its lines, keeping the empty ones.
    ///
    /// A final newline ends the last line, and does not start another.
    ///
    /// @param[in] defs_as_string The text of the definition.
    ///
    explicit DefsString(const std::string& defs_as_string);

    // Disable copy (and move) semantics
    DefsString(const DefsString&)                  = delete;
    const DefsString& operator=(const DefsString&) = delete;

    bool good() const;
    void getline(std::string& line);
    bool empty() const { return empty_; }

private:
    std::vector<std::string> lines_{};
    size_t line_pos_{0};
    bool empty_{true};
};

// This class is used to parse the DEFS file.
// The file can be of different styles:
//    DEFS: This is the structure only (default)
//    STATE: structure + state
//    MIGRATE: structure + state (No checking, and no externs and fault tolerant)
class DefsStructureParser {
public:
    DefsStructureParser(Defs* defsfile, const std::string& file_name);
    DefsStructureParser(Defs* defsfile, const std::string& def_str, bool);

    ///
    /// @brief Prepares the parse of the definition of a node.
    ///
    /// The style is either:
    ///  - MIGRATE: skips an unknown statement, and records it in the faults;
    ///  - DEFS: reads each line as in a definition file, and fails at an unknown statement or at a second node outside
    ///    the first one. An extern outside a node is skipped, as it has no effect.
    ///
    /// @param[in] defs_node_string The definition of the node.
    /// @param[in] style The style of the definition.
    ///
    explicit DefsStructureParser(const std::string& defs_node_string, PrintStyle::Type_t style = PrintStyle::MIGRATE);

    // Disable copy (and move) semantics
    DefsStructureParser(const DefsStructureParser&)            = delete;
    DefsStructureParser& operator=(const DefsStructureParser&) = delete;
    DefsStructureParser(DefsStructureParser&&)                 = delete;
    DefsStructureParser& operator=(DefsStructureParser&&)      = delete;

    ~DefsStructureParser();

    /// Parse the definition file, *AND* check expressions and limits
    /// return true if parse and check are OK, false otherwise
    /// if false is returned, and error message is also returned
    bool doParse(std::string& errorMsg, std::string& warningMsg);

    ///
    /// @brief Indicates whether every line was parsed.
    ///
    /// This distinguishes the two failures of doParse(): a line that is not valid, or a failed check of the
    /// expressions and limits, made once every line is parsed.
    ///
    /// @return True once doParse() has parsed every line, false otherwise.
    ///
    bool parsed_every_line() const { return parsed_every_line_; }

    /// The string passed to the DefsStructureParser is node string
    /// Only used when constructor is DefsStructureParser(const std::string& defs_node_string);
    node_ptr the_node_ptr() const { return the_node_ptr_; }

    // return the file/string type read in.
    PrintStyle::Type_t get_file_type() const { return file_type_; }

    // warn about tokens not understood.
    std::string& faults() { return faults_; }

protected: // allow test code access
    bool do_parse_file(std::string& errorMsg);
    bool do_parse_string(std::string& errorMsg);

private:
    bool parsing_node_string_;
    bool parsed_every_line_{false};
    ecf::File_r infile_;
    Defs* defsfile_;
    DefsParser defsParser_; // Child parsers will be deleted as well
    int lineNumber_;
    PrintStyle::Type_t file_type_;
    DefsString defs_as_string_;
    node_ptr the_node_ptr_;

    std::stack<std::pair<Node*, const Parser*>> nodeStack_; // stack of nodes used in parsing
    std::vector<std::string> multi_statements_per_line_vec_;
    std::string faults_; // In MIGRATE mode we ignore unrecognised tokens, store here for later reporting
    std::string error_;
    std::unordered_map<Node*, bool> defStatusMap_; // check for duplicates
    friend class Parser;

private:
    // read in the next line form the defs file
    void getNextLine(std::string& line);
    void getNextStringLine(std::string& line);
    bool do_parse_line(const std::string& line, std::vector<std::string>& lineTokens, std::string& errorMsg);
    bool semiColonInEditVariable();

    ///
    /// @brief Stores a node that is not inside another one.
    ///
    /// @param[in] node The node.
    /// @throws std::runtime_error When the definition of a node, in the DEFS style, holds more than one such node.
    ///
    void set_node_ptr(node_ptr node);
    bool parsing_node_string() const { return parsing_node_string_; }

    // store file type read in
    void set_file_type(PrintStyle::Type_t t) { file_type_ = t; }

    friend class FamilyParser; // access set_node_ptr(), parsing_node_string()
    friend class SuiteParser;  // access set_node_ptr(), parsing_node_string()
    friend class TaskParser;   // access set_node_ptr(), parsing_node_string()
    friend class AliasParser;  // access set_node_ptr(), parsing_node_string()
    friend class TriggerCompleteParser;
    friend class DefsStateParser;
};
