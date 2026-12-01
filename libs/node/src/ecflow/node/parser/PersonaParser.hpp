// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "ecflow/node/parser/Parser.hpp"

///
/// @brief Parses the `persona <user>` attribute of a suite, family or task.
///
class PersonaParser : public Parser {
public:
    ///
    /// @brief Constructs the parser of the keyword, within a definition parser.
    ///
    /// @param[in] p The definition parser holding the node stack.
    ///
    explicit PersonaParser(DefsStructureParser* p)
        : Parser(p) {}

    /// @brief Returns the keyword parsed, persona.
    const char* keyword() const override { return "persona"; }

    ///
    /// @brief Adds the Persona of a line to the node at the top of the node stack.
    ///
    /// @param[in] line The line, for the error messages.
    /// @param[in] lineTokens The tokens of the line: the keyword, the user, then an optional comment.
    /// @return true.
    /// @throws std::runtime_error if the user is missing or followed by another value, if the user is not a valid
    ///         account name, if no node is open, or if the node cannot hold the Persona (an alias, or a node that has
    ///         one already).
    ///
    bool doParse(const std::string& line, std::vector<std::string>& lineTokens) override;
};
