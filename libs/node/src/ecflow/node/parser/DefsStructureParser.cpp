// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/parser/DefsStructureParser.hpp"

#include <sstream>
#include <stdexcept>

#include "ecflow/core/Str.hpp"
#include "ecflow/core/Version.hpp"
#include "ecflow/node/Defs.hpp"

// #define DEBUG_PARSER 1

using namespace ecf;

/////////////////////////////////////////////////////////////////////////////////////
DefsStructureParser::DefsStructureParser(Defs* defsfile, const std::string& file_name)
    : parsing_node_string_(false),
      infile_(file_name),
      defsfile_(defsfile),
      defsParser_(this),
      lineNumber_(0),
      file_type_(PrintStyle::DEFS),
      defs_as_string_() {
    if (!infile_.ok()) {
        error_ = MESSAGE("DefsStructureParser::DefsStructureParser: Unable to open file! "
                         << infile_.file_name() << "\n\n"
                         << Version::description() << "\n");
    }
}

DefsStructureParser::DefsStructureParser(Defs* defsfile, const std::string& str, bool)
    : parsing_node_string_(false),
      infile_(""),
      defsfile_(defsfile),
      defsParser_(this),
      lineNumber_(0),
      file_type_(PrintStyle::DEFS),
      defs_as_string_(str) {
    if (defs_as_string_.empty()) {
        error_ = MESSAGE("DefsStructureParser::DefsStructureParser :  Unable to parse empty string\n\n"
                         << Version::description() << "\n");
    }
}

DefsStructureParser::DefsStructureParser(const std::string& defs_node_string, PrintStyle::Type_t style)
    : parsing_node_string_(true),
      infile_(""),
      defsfile_(nullptr),
      defsParser_(this, true /* only parse nodes */),
      lineNumber_(0),
      file_type_(style),
      defs_as_string_(defs_node_string) {
    if (defs_as_string_.empty()) {
        error_ = MESSAGE("DefsStructureParser::DefsStructureParser :  Unable to parse empty string\n\n"
                         << Version::description() << "\n");
    }
}

DefsStructureParser::~DefsStructureParser() {
#ifdef SHOW_PARSER_STATS
    defsParser_.printStats();
#endif
}

bool DefsStructureParser::doParse(std::string& errorMsg, std::string& warningMsg) {
    if (!error_.empty()) {
        errorMsg = error_;
        return false;
    }

    if (defs_as_string_.empty()) {
        if (!do_parse_file(errorMsg)) {
            return false;
        }
    }
    else {
        if (!do_parse_string(errorMsg)) {
            return false;
        }
    }

    parsed_every_line_ = true;

    if (PrintStyle::is_persist_style(file_type_) || parsing_node_string_) {
        warningMsg += faults_;
        return true;
    }

    // Note:: if parsing_node_string_ == false, then defsfile_ == NULL
    // Now parse the trigger/complete expressions and resolve in-limits
    return defsfile_->check(errorMsg, warningMsg);
}

bool DefsStructureParser::do_parse_file(std::string& errorMsg) {
    std::vector<std::string> lineTokens;
    lineTokens.reserve(64);
    std::string line;
    line.reserve(1024);
    while (infile_.good() || !multi_statements_per_line_vec_.empty()) {
        getNextLine(line); // will increment lineNumer_
        if (!do_parse_line(line, lineTokens, errorMsg)) {
            return false;
        }
    }
    return true;
}

bool DefsStructureParser::do_parse_string(std::string& errorMsg) {
    std::vector<std::string> lineTokens;
    lineTokens.reserve(64);
    std::string line;
    line.reserve(1024);
    while (defs_as_string_.good() || !multi_statements_per_line_vec_.empty()) {
        getNextLine(line); // will increment lineNumer_
        if (!do_parse_line(line, lineTokens, errorMsg)) {
            the_node_ptr_ = node_ptr();
            return false;
        }
    }
    return true;
}

bool DefsStructureParser::do_parse_line(const std::string& line,
                                        std::vector<std::string>& lineTokens,
                                        std::string& errorMsg) {
    lineTokens.clear(); // This is re-used, hence clear up front
    ecf::algorithm::split_at(lineTokens, line);
    if (lineTokens.empty()) {
        return true; // ignore empty lines
    }

    // Process each line, according to the parser which is on *top* of the stack
    // If the *top* of the stack is empty use the DefsParser
    Parser* theCurrentParser = (nodeStack_.empty()) ? &defsParser_ : const_cast<Parser*>(nodeStack_.top().second);
    if (theCurrentParser == nullptr) {
        errorMsg =
            MESSAGE("No parser found: Could not parse '" << line << "' around line number " << lineNumber_ << "\n"
                                                         << Version::description() << "\n\n");
        return false;
    }

    try {
        // Note: if the chosen parser does not recognise first token then the parent parser has a go at parsing.
        //       If first token begins with '#' it is ignored
        // cout << "DefsStructureParser::currentParser() = " << theCurrentParser->keyword() << "\n";
        theCurrentParser->doParse(line, lineTokens);
    }
    catch (std::exception& e) {
        errorMsg = MESSAGE(e.what() << "\n"
                                    << "Could not parse '" << line << "' around line number " << lineNumber_ << "\n"
                                    << Version::description() << "\n\n");
        return false;
    }
    return true;
}

void DefsStructureParser::getNextLine(std::string& line) {
    // *ALL* the handling of multiple statements per line are handled in this function
    // The presence of ';' signals multiple statements per line.
    if (multi_statements_per_line_vec_.empty()) {
        if (defs_as_string_.empty()) {
            infile_.getline(line);
        }
        else {
            defs_as_string_.getline(line);
        }
        lineNumber_++;
        if (PrintStyle::is_persist_style(file_type_)) {
            return; // ignore multiline for migrate, *BECAUSE* *history* for group command uses ';'
        }

        if (!line.empty()) {

            // See if there are multi statements per line, i.e., task a; task b; task b # comment
            if (line.find(';') != std::string::npos) {

                // ignore lines which have ';' but start with a comment.  i.e.
                //     # task a, task b
                /// calling trim can be very expensive, hence avoid if possible
                std::vector<std::string> lineTokens;
                ecf::algorithm::split_at(lineTokens, line);
                if (!lineTokens.empty()) {
                    if (lineTokens[0][0] == '#') {
                        // found leading_comment can ignore this line
                        return;
                    }

                    // Cannot properly handle labels with ';'. ECFLOW-1554   label foo "a;b;c"
                    // Just assume labels are on one line. Hence we do not support multiple labels on one line
                    if (lineTokens[0] == "label") {
                        return;
                    }
                }

                // Handle multiple statement with # comment at the end
                //      suite fred; task a; task b; endsuite   # suite fred; task a; task b; endsuite
                // Remove comment at the end, to avoid adding to list of tokens
                std::string::size_type commentPos = line.find('#');
                if (commentPos != std::string::npos) {
                    line = line.substr(0, commentPos);
                }

                ecf::algorithm::split_at(multi_statements_per_line_vec_, line, ";");
                if (multi_statements_per_line_vec_.empty()) {
                    // no statement at all, e.g. ';' or ';;' or ';# comment', treat as an empty line
                    line.clear();
                    return;
                }

                if (semiColonInEditVariable()) {
                    // clear multi_statements_per_line_vec_ since we cannot cope with ';' in variable value
                    // hence    edit VAR1 'A;B';   edit VAR2 "b;C"
                    // will be treated as one variable and not two
                    // TODO need more sophisticated parsing
                    multi_statements_per_line_vec_.clear();
                }
                else {
                    line = *(multi_statements_per_line_vec_.begin());
                    multi_statements_per_line_vec_.erase(multi_statements_per_line_vec_.begin());
                }
            }
        }
    }
    else {
        line = *(multi_statements_per_line_vec_.begin());
        multi_statements_per_line_vec_.erase(multi_statements_per_line_vec_.begin());
    }

#ifdef DEBUG_PARSER
    Parser* theParser = currentParser();
    if (theParser == NULL) {
        cout << lineNumber_ << ": '" << line << "'              parser( NULL ) node(";
    }
    else {
        cout << lineNumber_ << ": '" << line << "'              parser(" << theParser->keyword() << ") ";
        if (theParser->parent()) {
            cout << " parent_parser(" << theParser->parent()->keyword() << ")";
        }
        cout << " node(";
    }

    if (!nodeStack_.empty()) {
        cout << nodeStack_top()->debugType() << " : " << nodeStack_top()->name() << ")\n";
    }
    else {
        cout << "NULL)\n";
    }
#endif
}

void DefsStructureParser::set_node_ptr(node_ptr node) {
    if (parsing_node_string_ && file_type_ == PrintStyle::DEFS && the_node_ptr_) {
        throw std::runtime_error("Only one node is expected");
    }
    the_node_ptr_ = node;
}

bool DefsStructureParser::semiColonInEditVariable() {
    if (multi_statements_per_line_vec_[0].find("edit") != std::string::npos) {
        // all statements must start with a edit, else we have a semi colon inside variable
        //    edit A fred;        edit B bill         # valid
        //    edit A 'fred;bill'; edit B 'bill;bill'  # Cannot cope with this, will be ONE variable !!!!
        for (auto& i : multi_statements_per_line_vec_) {
            ecf::algorithm::trim(i);
            if (i.find("edit") != 0) {
                return true;
            }
        }
    }
    return false;
}

////////////////////////////////////////////////////////////////////////////////////////////////
DefsString::DefsString(const std::string& defs_as_string)
    : empty_(defs_as_string.empty()) {
    if (!empty_) {
        ecf::algorithm::split_fields_at(lines_, defs_as_string, "\n");
        if (lines_.back().empty()) {
            lines_.pop_back(); // the final newline ends the last line, and does not start another
        }
    }
}

bool DefsString::good() const {
    return line_pos_ < lines_.size();
}

void DefsString::getline(std::string& line) {
    if (!good()) {
        line.clear(); // no line left: provide an empty line
        return;
    }
    line = lines_[line_pos_++];
}
