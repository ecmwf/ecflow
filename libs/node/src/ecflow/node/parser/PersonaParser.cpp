// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/parser/PersonaParser.hpp"

#include <stdexcept>

#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/node/Node.hpp"

bool PersonaParser::doParse(const std::string& line, std::vector<std::string>& lineTokens) {
    // expected format:
    //    persona <user>   # any comment after a first # is ignored
    if (lineTokens.size() < 2 || lineTokens.at(1).front() == '#') {
        throw std::runtime_error("PersonaParser::doParse: Missing Persona value: " + line);
    }
    if (lineTokens.size() > 2 && lineTokens.at(2).front() != '#') {
        throw std::runtime_error("PersonaParser::doParse: A Persona takes a single value: " + line);
    }
    if (nodeStack().empty()) {
        throw std::runtime_error(
            "PersonaParser::doParse: Could not add the Persona as the node stack is empty at line: " + line);
    }

    nodeStack_top()->addPersona(ecf::PersonaAttr::create(lineTokens.at(1)));
    return true;
}
