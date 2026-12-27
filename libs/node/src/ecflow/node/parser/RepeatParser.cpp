// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "ecflow/node/parser/RepeatParser.hpp"

#include <stdexcept>

#include "ecflow/attribute/RepeatInstant.hpp"
#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Extract.hpp"
#include "ecflow/core/Str.hpp"
#include "ecflow/node/Node.hpp"
#include "ecflow/node/parser/DefsStructureParser.hpp"

using namespace ecf;

bool RepeatParser::doParse(const std::string& line, std::vector<std::string>& lineTokens) {
    size_t line_token_size = lineTokens.size();
    if (line_token_size < 3) {
        throw std::runtime_error("RepeatParser::doParse: Invalid repeat " + line);
    }
    if (nodeStack().empty()) {
        throw std::runtime_error("RepeatParser::doParse: Could not add repeat as node stack is empty at line: " + line);
    }

    std::string errorMsg = "Invalid repeat : ";
    errorMsg += line;

    if (lineTokens[1] == "date") {
        // repeat date VARIABLE yyyymmdd yyyymmdd [delta]
        if (line_token_size < 5) {
            throw std::runtime_error(errorMsg);
        }

        std::string name = lineTokens[2];
        int startYMD     = Extract::ymd(lineTokens[3], errorMsg);
        int endYMD       = Extract::ymd(lineTokens[4], errorMsg);
        int delta        = Extract::optional_value<int>(lineTokens, 5, 1, errorMsg);
        RepeatDate rep(name, startYMD, endYMD, delta);
        int value = 0;
        if (get_value(lineTokens, value)) {
            rep.set_value(value);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "datetime") {
        // repeat datetime VARIABLE yyyy-mm-ddTMM:HH:SS yyyy-mm-ddTMM:HH:SS [HH[:MM[:SS]]]
        if (line_token_size < 5) {
            throw std::runtime_error(errorMsg);
        }

        std::string name = lineTokens[2];
        Instant startYMD = ecf::repeat::parse_instant(lineTokens[3]);
        Instant endYMD   = ecf::repeat::parse_instant(lineTokens[4]);
        Duration delta   = Duration::of_seconds(86400); // by default, consider delta = 24 hours
        if (line_token_size >= 6) {
            delta = ecf::repeat::parse_duration(lineTokens[5]);
        }
        RepeatDateTime rep(name, startYMD, endYMD, delta);
        ecf::Instant value;
        if (get_value(lineTokens, value)) {
            const long seconds = ecf::repeat::to_seconds(value);
            ecf::repeat::require_savable(seconds,
                                         "RepeatParser::doParse: repeat datetime " + name + ", the value " +
                                             ecf::repeat::format(value));
            rep.set_value(seconds);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "datelist") {

        if (line_token_size < 4) {
            throw std::runtime_error(errorMsg);
        }

        // repeat datelist VARIABLE "YYYYMMDD" "YYYYMMDD" "YYYYMMDD" # comment
        std::string name = lineTokens[2];
        std::vector<int> theEnums;
        theEnums.reserve(line_token_size);
        for (size_t i = 3; i < line_token_size; i++) {
            std::string theEnum = lineTokens[i];
            if (theEnum[0] == '#') {
                break;
            }

            // remove quotes, as they get added back when we persist
            ecf::algorithm::remove_double_quotes(theEnum);
            ecf::algorithm::remove_single_quotes(theEnum);

            int date = 0;
            try {
                date = ecf::convert_to<int>(theEnum);
            }
            catch (const ecf::bad_conversion&) {
                throw std::runtime_error("RepeatParser::doParse: repeat datelist " + name +
                                         ", invalid date : " + theEnum);
            }
            theEnums.push_back(date);
        }
        if (theEnums.empty()) {
            throw std::runtime_error(errorMsg);
        }

        RepeatDateList rep(name, theEnums);
        int index = 0; // This is *assumed to be the index* and not the value
        if (get_value(lineTokens, index)) {
            rep.set_value(index);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "datetimelist") {

        if (line_token_size < 4) {
            throw std::runtime_error(errorMsg);
        }

        // repeat datetimelist VARIABLE "yyyymmddTHHMMSS" "yyyymmddTHHMMSS" # index
        std::string name = lineTokens[2];
        std::vector<Instant> theList;
        theList.reserve(line_token_size);
        for (size_t i = 3; i < line_token_size; i++) {
            std::string token = lineTokens[i];
            if (token[0] == '#') {
                break;
            }

            // remove quotes, as they get added back when we persist
            ecf::algorithm::remove_double_quotes(token);
            ecf::algorithm::remove_single_quotes(token);

            try {
                theList.push_back(ecf::repeat::parse_instant(token));
            }
            catch (std::exception&) {
                throw std::runtime_error("RepeatParser::doParse: repeat datetimelist " + name +
                                         ", invalid datetime : " + token);
            }
        }
        if (theList.empty()) {
            throw std::runtime_error(errorMsg);
        }

        RepeatDateTimeList rep(name, theList);
        int index = 0; // This is *assumed to be the index* and not the value
        if (get_value(lineTokens, index)) {
            rep.set_value(index);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "enumerated") {

        if (line_token_size < 4) {
            throw std::runtime_error(errorMsg);
        }

        // repeat enumerated VARIABLE "first" "second" "last" # comment
        std::string name = lineTokens[2];
        std::vector<std::string> theEnums;
        theEnums.reserve(line_token_size);
        for (size_t i = 3; i < line_token_size; i++) {
            std::string theEnum = lineTokens[i];
            if (theEnum[0] == '#') {
                break;
            }

            // remove quotes, as they get added back when we persist
            ecf::algorithm::remove_single_quotes(theEnum);
            ecf::algorithm::remove_double_quotes(theEnum);

            theEnums.push_back(theEnum);
        }
        if (theEnums.empty()) {
            throw std::runtime_error(errorMsg);
        }

        RepeatEnumerated rep(name, theEnums);
        int index = 0; // This is *assumed to be the index* and not the value
        if (get_value(lineTokens, index)) {
            rep.set_value(index);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "integer") {
        // repeat integer VARIABLE start end [step]
        if (line_token_size < 5) {
            throw std::runtime_error(errorMsg);
        }

        std::string name = lineTokens[2];
        auto start       = Extract::value<int>(lineTokens[3], errorMsg);
        auto end         = Extract::value<int>(lineTokens[4], errorMsg);
        auto step        = Extract::optional_value<int>(lineTokens, 5, 1, errorMsg);
        RepeatInteger rep(name, start, end, step);
        int value = 0;
        if (get_value(lineTokens, value)) {
            rep.set_value(value);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "day") {
        // repeat day step [ yyyymmdd ]  # the step can be positive or negative
        // *** See RepeatAttr.h ***
        // *** We will not support end date until there is a clear requirement for this
        auto step = Extract::value<int>(lineTokens[2], "Invalid repeat day:");

        // report end date as a parser error
        if (line_token_size >= 4 && lineTokens[3][0] != '#') {
            throw std::runtime_error("RepeatParser::doParse: repeat day, <end-date> not supported: " + line);
        }
        // day has no state
        nodeStack_top()->addRepeat(Repeat(RepeatDay(step)));
    }
    else if (lineTokens[1] == "string") {

        if (line_token_size < 4) {
            throw std::runtime_error(errorMsg);
        }

        std::string name = lineTokens[2];
        std::vector<std::string> theEnums;
        theEnums.reserve(line_token_size);
        for (size_t i = 3; i < line_token_size; i++) {
            std::string theEnum = lineTokens[i];
            if (theEnum[0] == '#') {
                break;
            }

            // remove quotes, as they get added back when we persist
            ecf::algorithm::remove_single_quotes(theEnum);
            ecf::algorithm::remove_double_quotes(theEnum);

            theEnums.push_back(theEnum);
        }
        if (theEnums.empty()) {
            throw std::runtime_error(errorMsg);
        }

        RepeatString rep(name, theEnums);
        int index = 0;
        if (get_value(lineTokens, index)) {
            rep.set_value(index);
        }

        nodeStack_top()->addRepeat(Repeat(rep));
    }
    else if (lineTokens[1] == "month") {
        // repeat month step [ yyyymmdd ]  # the step can be positive or negative
        throw std::runtime_error("RepeatParser::doParse: repeat month not supported: " + line);

        //		int endDate = 0;
        //		int step = 0;
        //		extractDayMonthYear( lineTokens, step, endDate );
        //		nodeStack_top()->addRepeat( Repeat( RepeatMonth( step, endDate ) ) );
    }
    else if (lineTokens[1] == "year") {
        // repeat year step [ yyyymmdd ]  # the step can be positive or negative
        throw std::runtime_error("RepeatParser::doParse: repeat year not supported: " + line);
        //		int endDate = 0;
        //		int step = 0;
        //		extractDayMonthYear( lineTokens, step, endDate );
        //		nodeStack_top()->addRepeat( Repeat( RepeatYear( step, endDate ) ) );
    }
    else if (lineTokens[1] == "file") {
        // NOT SUPPORTED
    }
    else {
        throw std::runtime_error("RepeatParser::doParse: Invalid repeat " + line);
    }
    return true;
}

// void RepeatParser::extractDayMonthYear( const std::vector< std::string >& lineTokens,
//										int& x,
//										int& endDate )
//{
//	x = Extract::theInt( lineTokens[2], "invalid repeat" );
//	if ( lineTokens.size() >= 4 && lineTokens[3][0] != '#') {
//		std::string errorMsg = "Invalid repeat";
//		endDate = Extract::ymd( lineTokens[3], errorMsg );
//  	}
//	if ( ! nodeStack_top()->isSuite() ) {
//		throw std::runtime_error( "RepeatParser::doParse: Invalid repeat day/month/year only valid for suite "
//);
//	}
// }

bool RepeatParser::get_value(const std::vector<std::string>& lineTokens, int& value) const {
    // state
    if (rootParser()->get_file_type() != PrintStyle::DEFS) {
        // search back for comment
        // repeat integer VARIABLE start end [step] # value
        std::string token_after_comment;
        for (size_t i = lineTokens.size() - 1; i > 3; i--) {
            if (lineTokens[i] == "#") {
                // token after comment is the value
                value =
                    Extract::value<int>(token_after_comment, "RepeatParser::doParse, could not extract repeat value");
                return true;
            }
            else {
                token_after_comment = lineTokens[i];
            }
        }
    }
    return false;
}

bool RepeatParser::get_value(const std::vector<std::string>& lineTokens, Instant& value) const {
    // state
    if (rootParser()->get_file_type() != PrintStyle::DEFS) {
        // search back for comment
        // repeat integer VARIABLE start end [step] # value
        std::string token_after_comment;
        for (size_t i = lineTokens.size() - 1; i > 3; i--) {
            if (lineTokens[i] == "#") {
                // token after comment is the value
                value = ecf::repeat::parse_instant(token_after_comment);
                return true;
            }
            else {
                token_after_comment = lineTokens[i];
            }
        }
    }
    return false;
}
