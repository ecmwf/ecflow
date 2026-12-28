// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "ecflow/core/PrintStyle.hpp"
#include "ecflow/core/Serialization.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/DefsDelta.hpp"
#include "ecflow/node/Memento.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"
#include "ecflow/test/scaffold/Provisioning.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

//
// The tests in this file fix the exact form in which dates, times and durations are saved: as JSON, in the messages
// between client and server, and as text, in definitions and checkpoints. A client and a server of different versions,
// or on different platforms, rely on that form.
//
// The tests cover the values held as a point in time or as a duration: repeats, calendars, states, days, and the times
// of the attributes `time`, `today` and `cron`. The attributes that hold only integers, such as `clock`, `date`, `late`
// and `repeat date`, are outside the scope of this file. The run time of a node, saved only as text, is tested in
// TestDateTimeBehaviour.cpp.
//
// The expected forms are written in full. A round trip alone does not notice a change made both to what is written and
// to what is read, such as a count of microseconds in place of nanoseconds, the unit of the clock on some platforms.
//
// The tests use only text and numbers, and name no type for dates and times, so that they do not depend on the types
// used by the implementation.
//

namespace {

///
/// @brief Returns a JSON text without its layout, and without the name given to the saved object, which depends on the
/// compiler.
///
/// @param[in] json The text of an object with a single member, the saved object.
/// @return The text of the saved object, without any space outside the quoted texts.
///
std::string body_of(const std::string& json) {
    std::string text;
    bool quoted = false;
    for (char c : json) {
        if (c == '"') {
            quoted = !quoted;
        }
        if (quoted || (c != ' ' && c != '\n')) {
            text += c;
        }
    }
    const auto begin = text.find("\":") + 2;
    return text.substr(begin, text.size() - begin - 1);
}

///
/// @brief Saves an object as JSON.
///
/// @tparam T The type of the object.
/// @param[in] object The object.
/// @return The text, as returned by body_of.
///
template <typename T>
std::string json_of(const T& object) {
    std::string json;
    ecf::save_as_string(json, object);
    return body_of(json);
}

///
/// @brief Loads an object from JSON.
///
/// @tparam T The type of the object.
/// @param[out] object The object to load into.
/// @param[in] body The text, as returned by json_of.
/// @throws std::exception if the text is not valid.
///
template <typename T>
void load_json(T& object, const std::string& body) {
    ecf::restore_from_string(R"({"object":)" + body + "}", object);
}

///
/// @brief Tells whether a JSON text is refused.
///
/// @tparam T The type of the object, which has a default constructor.
/// @param[in] body The text, as returned by json_of.
/// @return true if the text cannot be loaded.
///
template <typename T>
bool is_json_refused(const std::string& body) {
    T object;
    try {
        load_json(object, body);
        return false;
    }
    catch (const std::exception&) {
        return true;
    }
}

///
/// @brief Returns the repeat loaded from JSON.
///
/// @param[in] body The text, as returned by json_of.
/// @return The repeat.
/// @throws std::exception if the text is not valid.
///
Repeat repeat_from_json(const std::string& body) {
    Repeat repeat;
    load_json(repeat, body);
    return repeat;
}

///
/// @brief Checks the JSON of an object, and that an object loaded from this JSON is saved in the same way.
///
/// @tparam T The type of the object, which has a default constructor.
/// @param[in] object The object.
/// @param[in] expected The JSON, as returned by json_of.
///
template <typename T>
void check_json(const T& object, const std::string& expected) {
    ECF_CHECK_EQUAL(json_of(object), expected);

    T loaded;
    load_json(loaded, expected);
    ECF_CHECK_EQUAL(json_of(loaded), expected);
}

///
/// @brief Returns the text of a checkpoint with the suite `/s`, already begun, and the task `/s/t`.
///
/// @param[in] attributes The lines of the attributes of the task.
/// @param[in] task_state The state written after the name of the task.
/// @param[in] calendar The state of the calendar of the suite.
/// @return The text of the checkpoint.
///
std::string checkpoint(const std::string& attributes,
                       const std::string& task_state = "state:queued",
                       const std::string& calendar =
                           "initTime:2012-Jul-16 16:19:35 suiteTime:2012-Jul-16 16:19:35 duration:00:00:00"
                           " initLocalTime:2012-Jul-16 16:19:35 lastTime:2012-Jul-16 16:19:35"
                           " calendarIncrement:00:01:00") {
    return "#5.0.0\n"
           "defs_state MIGRATE state>:queued cal_count:0\n"
           "suite s # begun:1 state:queued\n"
           "calendar " +
           calendar + "\n" + "task t # " + task_state + "\n" + attributes + "\nendsuite\n# enddef\n";
}

///
/// @brief Loads some definitions, which are required to be valid.
///
/// @param[in] text The text of the definitions, or of a checkpoint.
/// @return The definitions.
///
defs_ptr load(const std::string& text) {
    auto defs = Defs::create();
    std::string error, warning;
    ECF_REQUIREM(defs->restore_from_string(text, error, warning), {"Unable to load: ", error, "\n", text});
    return defs;
}

///
/// @brief Tells whether some definitions are refused.
///
/// @param[in] text The text of the definitions, or of a checkpoint.
/// @return true if the text cannot be loaded.
///
bool is_refused(const std::string& text) {
    auto defs = Defs::create();
    std::string error, warning;
    return !defs->restore_from_string(text, error, warning);
}

///
/// @brief Returns the first line of some definitions that starts with a text, without indentation.
///
/// @param[in] defs The definitions.
/// @param[in] start The start of the line.
/// @param[in] style The style in which the definitions are written.
/// @return The line, or an empty text if there is none.
///
std::string line_of(const Defs& defs, const std::string& start, PrintStyle::Type_t style = PrintStyle::MIGRATE) {
    std::istringstream in(ecf::as_string(defs, style));
    std::string line;
    while (std::getline(in, line)) {
        const auto first = line.find_first_not_of(' ');
        if (first != std::string::npos && line.compare(first, start.size(), start) == 0) {
            return line.substr(first);
        }
    }
    return "";
}

///
/// @brief Returns the line of a checkpoint for a repeat.
///
/// @param[in] repeat The repeat.
/// @return The line, without indentation.
///
std::string line_of(const Repeat& repeat) {
    Defs defs;
    defs.add_suite("s")->addRepeat(repeat);
    return line_of(defs, "repeat ");
}

///
/// @brief Returns the repeat of the task `/s/t`, as read from a checkpoint.
///
/// @param[in] line The line of the repeat.
/// @return The repeat.
///
Repeat repeat_from(const std::string& line) {
    return load(checkpoint(line))->findAbsNode("/s/t")->repeat();
}

///
/// @brief Returns the JSON of a date and time of a repeat: a count of nanoseconds since 1970.
///
/// @param[in] count The number of nanoseconds.
/// @param[in] is_first Whether the date and time is the first one of the message, which gives the version of the class.
/// @return The JSON.
///
std::string instant(const std::string& count, bool is_first = false) {
    return std::string("{") + (is_first ? R"("cereal_class_version":0,)" : "") +
           R"("value0":{"time_since_epoch":{"count":)" + count + "}}}";
}

///
/// @brief Returns the JSON of a repeat, from that of its members.
///
/// @param[in] type The type of the repeat.
/// @param[in] name The name of the variable.
/// @param[in] members The JSON of the other members.
/// @return The JSON.
///
std::string repeat_json(const std::string& type, const std::string& name, const std::string& members) {
    return R"({"cereal_class_version":0,"type_":{"polymorphic_id":2147483649,"polymorphic_name":")" + type +
           R"(","ptr_wrapper":{"valid":1,"data":{"cereal_class_version":0,"value0":{"name_":")" + name + R"("},)" +
           members + "}}}}";
}

///
/// @brief Returns the JSON of the repeat `datetime` called `T`.
///
/// @param[in] start The start, in nanoseconds since 1970.
/// @param[in] end The end, in nanoseconds since 1970.
/// @param[in] step The step, in nanoseconds.
/// @param[in] value The present value, in nanoseconds since 1970.
/// @return The JSON.
///
std::string
datetime_json(const std::string& start, const std::string& end, const std::string& step, const std::string& value) {
    return repeat_json("RepeatDateTime",
                       "T",
                       R"("start_":)" + instant(start, true) + R"(,"end_":)" + instant(end) +
                           R"(,"delta_":{"cereal_class_version":0,"value0":{"count":)" + step + R"(}},"value_":)" +
                           instant(value));
}

///
/// @brief Returns the JSON of the repeat `datetimelist` called `L`.
///
/// @param[in] values The dates and times, in nanoseconds since 1970.
/// @param[in] index The index of the present value.
/// @return The JSON.
///
std::string datetimelist_json(const std::vector<std::string>& values, int index) {
    std::string list;
    for (const auto& value : values) {
        list += (list.empty() ? "" : ",") + instant(value, list.empty());
    }
    return repeat_json(
        "RepeatDateTimeList", "L", R"("list_":[)" + list + R"(],"currentIndex_":)" + std::to_string(index));
}

///
/// @brief The start of the JSON of every change sent to a client.
///
const std::string memento_start = R"({"cereal_class_version":0,"value0":{"cereal_class_version":0},)";

} // namespace

ECF_TEST_SUITE(U_Node)

ECF_TEST_SUITE(T_DateTimeSerialisation)

///
/// @brief Verifies the text and the JSON of a datetime repeat, and that each one restores the same repeat, for values
///        on both sides of 1970 and up to the limits of the saved form, and for negative steps.
///
ECF_TEST_CASE(test_repeat_datetime_as_text_and_json) {
    struct Sample
    {
        std::string description;
        std::string line;
        std::string start, end, step, value; // in nanoseconds
    };
    const std::vector<Sample> samples{
        {"a present value different from the start",
         "repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 20260102T000000",
         "1767225600000000000",
         "1767398400000000000",
         "86400000000000",
         "1767312000000000000"},
        {"a present value equal to the start, which is not written",
         "repeat datetime T 20260101T000000 20260103T000000 24:00:00",
         "1767225600000000000",
         "1767398400000000000",
         "86400000000000",
         "1767225600000000000"},
        {"a completed repeat, with a present value after the end",
         "repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 20260104T000000",
         "1767225600000000000",
         "1767398400000000000",
         "86400000000000",
         "1767484800000000000"},
        {"a present value before the start",
         "repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 20251231T235959",
         "1767225600000000000",
         "1767398400000000000",
         "86400000000000",
         "1767225599000000000"},
        {"a negative step of less than one hour",
         "repeat datetime T 20260102T000000 20260101T000000 00:-30:00 # 20260101T233000",
         "1767312000000000000",
         "1767225600000000000",
         "-1800000000000",
         "1767310200000000000"},
        {"a negative step of less than one minute",
         "repeat datetime T 20260102T000000 20260101T000000 00:00:-1",
         "1767312000000000000",
         "1767225600000000000",
         "-1000000000",
         "1767312000000000000"},
        {"a negative step of more than one hour",
         "repeat datetime T 20260102T000000 20260101T000000 -1:30:15",
         "1767312000000000000",
         "1767225600000000000",
         "-5415000000000",
         "1767312000000000000"},
        {"a step of one second, across 1970",
         "repeat datetime T 19691231T235958 19700101T000001 00:00:01 # 19691231T235959",
         "-2000000000",
         "1000000000",
         "1000000000",
         "-1000000000"},
        {"a present value of zero",
         "repeat datetime T 19691231T000000 19700102T000000 24:00:00 # 19700101T000000",
         "-86400000000000",
         "86400000000000",
         "86400000000000",
         "0"},
        {"a step of more than 100 hours, over leap days",
         "repeat datetime T 20000229T120000 20240229T120000 1000:00:01",
         "951825600000000000",
         "1709208000000000000",
         "3600001000000000",
         "951825600000000000"},
        {"seconds beyond the range of 32 bits",
         "repeat datetime T 19011213T204551 20380119T031408 24:00:00 # 20380119T031407",
         "-2147483649000000000",
         "2147483648000000000",
         "86400000000000",
         "2147483647000000000"},
        {"the first and the last second that a count of nanoseconds can hold, and the longest step",
         "repeat datetime T 16770921T001244 19700101T000000 2562047:47:16 # 22620411T234716",
         "-9223372036000000000",
         "0",
         "9223372036000000000",
         "9223372036000000000"},
    };
    for (const auto& s : samples) {
        ECF_TEST_CONTEXT(s.description) {
            const std::string json = datetime_json(s.start, s.end, s.step, s.value);

            ECF_CHECK_EQUAL(line_of(*load(checkpoint(s.line)), "repeat "), s.line);
            check_json(repeat_from(s.line), json);
            ECF_CHECK_EQUAL(line_of(repeat_from_json(json)), s.line);
        }
    }
}

///
/// @brief Verifies the text and the JSON of a datetime list repeat, and that each one restores the same repeat, for
///        values in any order and up to the limits of the saved form.
///
ECF_TEST_CASE(test_repeat_datetimelist_as_text_and_json) {
    struct Sample
    {
        std::string description;
        std::string line;
        std::vector<std::string> values; // in nanoseconds
        int index;
    };
    const std::vector<Sample> samples{
        {"a single value", R"(repeat datetimelist L "20260101T000000")", {"1767225600000000000"}, 0},
        {"values out of order, and repeated",
         R"(repeat datetimelist L "20260102T000000" "20260101T000000" "20260102T000000" # 2)",
         {"1767312000000000000", "1767225600000000000", "1767312000000000000"},
         2},
        {"a completed list, with an index after the last value",
         R"(repeat datetimelist L "20260101T000000" "20260102T000000" # 2)",
         {"1767225600000000000", "1767312000000000000"},
         2},
        {"values around 1970, around 32 bits, and at the limits of a count of nanoseconds",
         R"(repeat datetimelist L "19691231T235959" "19700101T000000" "20380119T031408" "16770921T001244" "22620411T234716" # 1)",
         {"-1000000000", "0", "2147483648000000000", "-9223372036000000000", "9223372036000000000"},
         1},
    };
    for (const auto& s : samples) {
        ECF_TEST_CONTEXT(s.description) {
            const std::string json = datetimelist_json(s.values, s.index);

            ECF_CHECK_EQUAL(line_of(*load(checkpoint(s.line)), "repeat "), s.line);
            check_json(repeat_from(s.line), json);
            ECF_CHECK_EQUAL(line_of(repeat_from_json(json)), s.line);
        }
    }
}

///
/// @brief Verifies that the JSON of several repeats gives the version of each class only once, and restores every
///        repeat.
///
ECF_TEST_CASE(test_several_repeats_in_one_message) {
    // The version of a class is given only once in each message, with the first object of the class
    const std::vector<Repeat> repeats{
        repeat_from("repeat datetime T 20260101T000000 20260103T000000 24:00:00"),
        repeat_from(R"(repeat datetimelist L "20260101T000000")"),
        repeat_from("repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 20260102T000000"),
    };
    const std::string json = json_of(repeats);

    std::size_t count = 0;
    for (auto at = json.find("cereal_class_version"); at != std::string::npos;
         at      = json.find("cereal_class_version", at + 1)) {
        ++count;
    }
    ECF_CHECK_EQUAL(count, 5); // Repeat, RepeatDateTime, RepeatDateTimeList, and the types of a time and of a step
    ECF_CHECK(json.find(R"("list_":[)" + instant("1767225600000000000") + "]") != std::string::npos);

    std::vector<Repeat> restored;
    load_json(restored, json);
    ECF_REQUIRE_EQUAL(restored.size(), repeats.size());
    for (std::size_t i = 0; i < repeats.size(); ++i) {
        ECF_CHECK_EQUAL(line_of(restored[i]), line_of(repeats[i]));
    }
}

///
/// @brief Verifies that the JSON of a default datetime repeat holds 1970 and a step of zero, not an unset value.
///
ECF_TEST_CASE(test_default_repeat_datetime_as_json) {
    // A repeat without values holds 1970 and a step of zero, not an unset value
    const std::string json = json_of(Repeat(RepeatDateTime()));
    ECF_CHECK(json.find(R"("start_":)" + instant("0", true) + R"(,"end_":)" + instant("0")) != std::string::npos);
    ECF_CHECK(json.find(R"("value0":{"count":0}},"value_":)" + instant("0")) != std::string::npos);
}

///
/// @brief Verifies that a datetime repeat read from JSON with fractions of a second is written as text in whole
///        seconds, rounded towards 1970.
///
ECF_TEST_CASE(test_fraction_of_a_second_in_the_json_of_a_repeat) {
    // The text of a repeat has whole seconds only. A fraction received is not shown: the time is rounded towards 1970.
    const auto repeat = repeat_from_json(
        datetime_json("1767225600500000000", "1767398400999999000", "86400000000000", "1767312000000001000"));
    ECF_CHECK_EQUAL(line_of(repeat), "repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 20260102T000000");

    const auto before = repeat_from_json(datetime_json("-1500000000", "1500000000", "1000000000", "-500000000"));
    ECF_CHECK_EQUAL(line_of(before), "repeat datetime T 19691231T235959 19700101T000001 00:00:01 # 19700101T000000");
}

///
/// @brief Verifies that the JSON of a datetime repeat is refused when a value has another type or form, or a member has
///        another name.
///
ECF_TEST_CASE(test_invalid_json_of_a_repeat_is_refused) {
    const std::string valid =
        datetime_json("1767225600000000000", "1767398400000000000", "86400000000000", "1767225600000000000");
    ECF_REQUIRE(!is_json_refused<Repeat>(valid));

    const std::vector<std::pair<std::string, std::string>> changes{
        {R"("count":86400000000000)", R"("count":"24:00:00")"},
        {R"("count":86400000000000)", R"("count":null)"},
        {R"("count":86400000000000)", R"("ticks":86400000000000)"},
        {R"("count":1767398400000000000)", R"("count":"20260103T000000")"},
        {R"("count":1767398400000000000)", R"("count":1767398400000000000.5)"},
        {R"("time_since_epoch":{"count":1767398400000000000})", R"("ptime":"2026-Jan-03 00:00:00")"},
        {R"("delta_")", R"("step_")"},
    };
    for (const auto& [from, to] : changes) {
        std::string invalid = valid;
        invalid.replace(invalid.find(from), from.size(), to);
        ECF_CHECKM(is_json_refused<Repeat>(invalid), {to, " is accepted"});
    }
}

///
/// @brief Verifies that every style of definition writes the datetime repeats, that only the one without state leaves
///        out the present value, and that the styles used to save and to send are read back.
///
ECF_TEST_CASE(test_repeats_in_every_style_of_definition) {
    // Only a definition without state leaves out the present value
    const std::vector<std::pair<std::string, std::string>> lines{
        {"repeat datetime T 20260101T000000 20260103T000000 24:00:00", " # 20260102T000000"},
        {R"(repeat datetimelist L "20260101T000000" "20260102T000000")", " # 1"},
    };
    for (const auto& [attributes, value] : lines) {
        const auto defs = load(checkpoint(attributes + value));
        ECF_CHECK_EQUAL(line_of(*defs, "repeat ", PrintStyle::DEFS), attributes);
        for (auto style : {PrintStyle::STATE, PrintStyle::MIGRATE, PrintStyle::NET}) {
            ECF_CHECK_EQUAL(line_of(*defs, "repeat ", style), attributes + value);
        }
        for (auto style : {PrintStyle::MIGRATE, PrintStyle::NET}) {
            const auto reloaded = load(ecf::as_string(*defs, style));
            ECF_CHECK_EQUAL(line_of(*reloaded, "repeat "), attributes + value);
        }
    }
}

///
/// @brief Verifies the notations of the step and of the list accepted for the datetime repeats of a definition, and the
///        single form in which they are written.
///
ECF_TEST_CASE(test_notations_of_a_repeat_accepted_in_a_definition) {
    // The attributes given, and the ones written afterwards
    const std::string up   = "datetime T 20260101T000000 20260103T000000";
    const std::string down = "datetime T 20260103T000000 20260101T000000";
    const std::vector<std::pair<std::string, std::string>> notations{
        {up, up + " 24:00:00"},
        {up + " 6", up + " 06:00:00"},
        {up + " 6:5", up + " 06:05:00"},
        {up + " +00:00:01", up + " 00:00:01"},
        {up + " 100", up + " 100:00:00"},
        {down + " -1", down + " -1:00:00"},
        {down + " -00:30:00", down + " 00:-30:00"},
        {down + " 00:-30:00", down + " 00:-30:00"},
        {down + " -00:00:05", down + " 00:00:-5"},
        {"datetimelist L 20260101T000000 '20260102T000000'", R"(datetimelist L "20260101T000000" "20260102T000000")"},
    };
    for (const auto& [given, written] : notations) {
        const auto defs = load("suite s\nrepeat " + given + "\nendsuite\n");
        ECF_CHECK_EQUAL(line_of(*defs, "repeat ", PrintStyle::DEFS), "repeat " + written);
    }
}

///
/// @brief Verifies that a definition is refused when a datetime repeat has an invalid time or step, a step in the wrong
///        direction, or an empty list.
///
ECF_TEST_CASE(test_invalid_repeats_in_a_definition_are_refused) {
    for (const std::string invalid : {"datetime T 20260101T000000 20260103T000000 00:00:00",
                                      "datetime T 20260101T000000 20260103T000000 00:60:00",
                                      "datetime T 20260101T000000 20260103T000000 00:00:60",
                                      "datetime T 20260101T000000 20260103T000000 00:00:01.5",
                                      "datetime T 20260101T000000 20260103T000000 01:-30:00",
                                      "datetime T 20260101T000000 20260103T000000 one",
                                      "datetime T 20260101T000000 20260103T000000 -24:00:00",
                                      "datetime T 20260103T000000 20260101T000000 24:00:00",
                                      "datetime T 20260101T240000 20260103T000000 24:00:00",
                                      "datetime T 20260101T006000 20260103T000000 24:00:00",
                                      "datetime T 20260229T000000 20260303T000000 24:00:00",
                                      "datetime T 20261301T000000 20270103T000000 24:00:00",
                                      "datetime T 2026-Jan-01 20260103T000000 24:00:00",
                                      R"(datetimelist L "20260101T000000" "20260229T000000")",
                                      R"(datetimelist L "")",
                                      "datetimelist L"}) {
        ECF_CHECKM(is_refused("suite s\nrepeat " + invalid + "\nendsuite\n"), {invalid, " is accepted"});
    }
}

///
/// @brief Verifies that a definition or a checkpoint is refused when a datetime repeat has a time or a step that cannot
///        be saved, and that the error of a definition gives the reason.
///
ECF_TEST_CASE(test_repeats_that_cannot_be_saved_are_refused) {
    // The JSON holds a count of nanoseconds since 1970, in 64 bits
    for (const std::string invalid : {"repeat datetime T 20260101T000000 23000101T000000 24:00:00",
                                      "repeat datetime T 23000101T000000 23000103T000000 24:00:00",
                                      "repeat datetime T 16000101T000000 20260101T000000 24:00:00",
                                      "repeat datetime T 20260101T000000 99991231T000000",
                                      "repeat datetime T 20260101T000000 22620411T234716 24:00:00",
                                      "repeat datetime T 20260101T000000 20260103T000000 2562047:47:17",
                                      R"(repeat datetimelist L "20260101T000000" "22620411T234717")"}) {
        ECF_CHECKM(is_refused("suite s\n" + invalid + "\nendsuite\n"), {invalid, " is accepted"});
        ECF_CHECKM(is_refused(checkpoint(invalid)), {invalid, " is accepted in a checkpoint"});
    }
    ECF_CHECK(is_refused(checkpoint("repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 23000101T000000")));
    ECF_CHECK(is_refused(checkpoint("repeat datetime T 20260101T000000 20260103T000000 24:00:00 # 16000101T000000")));

    // The error gives the reason
    std::string error, warning;
    Defs defs;
    const std::string list = R"(repeat datetimelist L "20260101T000000" "22620411T234717")";
    ECF_CHECK(!defs.restore_from_string("suite s\n" + list + "\nendsuite\n", error, warning));
    ECF_CHECKM(error.find("22620411T234717 is outside the range") != std::string::npos, error);
}

///
/// @brief Verifies that a trigger can compare a datetime repeat with a date that a repeat could not save, and is
///        written as it was read.
///
ECF_TEST_CASE(test_trigger_with_a_date_beyond_the_range_of_the_repeats) {
    // An expression is saved as text, without a limit
    const std::string trigger = "trigger /s:T < 99991231T000000";
    const auto defs =
        load("suite s\nrepeat datetime T 20260101T000000 20260103T000000\ntask t\n" + trigger + "\nendsuite\n");
    ECF_CHECK_EQUAL(line_of(*defs, "trigger "), trigger);
}

///
/// @brief Verifies the JSON of the messages that send a changed datetime repeat to a client, as a whole and as its
///        present value alone, also outside the range of 32-bit seconds.
///
ECF_TEST_CASE(test_change_of_a_repeat_sent_to_a_client) {
    check_json(
        NodeRepeatMemento(repeat_from("repeat datetime T 20260102T000000 20260101T000000 00:-30:00")),
        memento_start + R"("repeat_":)" +
            datetime_json("1767312000000000000", "1767225600000000000", "-1800000000000", "1767312000000000000") + "}");
    check_json(NodeRepeatMemento(repeat_from(R"(repeat datetimelist L "19691231T235959" "20260101T000000" # 1)")),
               memento_start + R"("repeat_":)" + datetimelist_json({"-1000000000", "1767225600000000000"}, 1) + "}");

    // The present value alone is a number of seconds since 1970, or an index
    check_json(NodeRepeatIndexMemento(
                   repeat_from("repeat datetime T 19011213T204551 20380119T031408 24:00:00 # 20380119T031408")),
               memento_start + R"("index_or_value_":2147483648})");
    check_json(NodeRepeatIndexMemento(repeat_from("repeat datetime T 19011213T204551 20380119T031408 24:00:00")),
               memento_start + R"("index_or_value_":-2147483649})");
    check_json(NodeRepeatIndexMemento(repeat_from(R"(repeat datetimelist L "20260101T000000" "20260102T000000" # 1)")),
               memento_start + R"("index_or_value_":1})");
}

///
/// @brief Verifies the JSON of the message that sends a changed state, with its duration, to a client, the same form of
///        the duration in a whole definition, and the text of the state.
///
ECF_TEST_CASE(test_change_of_a_state_sent_to_a_client) {
    // The duration given, and the ones written afterwards as JSON and as text
    struct Sample
    {
        std::string given, json, text;
    };
    for (const auto& s : std::vector<Sample>{{"", "00:00:00", ""},
                                             {" dur:00:00:01", "00:00:01", " dur:00:00:01"},
                                             {" dur:9742:11:35", "9742:11:35", " dur:9742:11:35"},
                                             {" dur:00:00:00.000001", "00:00:00.000001", ""},
                                             {" dur:00:00:01.000001", "00:00:01.000001", " dur:00:00:01.000001"},
                                             {" dur:-00:30:00", "-00:30:00", " dur:-00:30:00"}}) {
        const auto defs  = load(checkpoint("", "state:complete" + s.given));
        const auto state = defs->findAbsNode("/s/t")->get_state();
        check_json(NodeStateMemento(std::make_pair(state.first.state(), state.second)),
                   memento_start + R"("state_":{"first":1,"second":{"duration":")" + s.json + R"("}}})");
        ECF_CHECK_EQUAL(line_of(*defs, "task t"), "task t # state:complete" + s.text);

        // The duration has the same form in a whole node, where the state is an object of its own
        std::string json;
        ecf::save_as_string(json, *defs);
        json.erase(std::remove_if(json.begin(), json.end(), [](unsigned char c) { return std::isspace(c); }),
                   json.end());
        ECF_CHECKM(json.find(R"("st_":{"first":{"st_":1},"second":{"duration":")" + s.json + R"("}})") !=
                       std::string::npos,
                   {"Unexpected state in:\n", json});
    }
}

///
/// @brief Verifies the JSON of the messages that send a changed time, today or cron attribute to a client, with a
///        relative time and with an absolute one.
///
ECF_TEST_CASE(test_change_of_a_time_sent_to_a_client) {
    // The duration is that of a time relative to the start of the suite
    const std::string relative = R"("start_":{"h_":0,"m_":30},"relativeDuration_":{"duration":"00:29:59"},)"
                                 R"("relativeToSuiteStart_":true)";
    const std::string none     = R"("start_":{"h_":10,"m_":0})";
    const std::string state    = " # relativeDuration/00:29:59";

    const auto defs = load(checkpoint("time +00:30" + state + "\ntime 10:00\ntoday +00:30" + state +
                                      "\ntoday 10:00\ncron +00:30" + state + "\ncron 10:00"));
    const auto node = defs->findAbsNode("/s/t");
    ECF_REQUIRE_EQUAL(node->timeVec().size(), 2);
    ECF_REQUIRE_EQUAL(node->todayVec().size(), 2);
    ECF_REQUIRE_EQUAL(node->crons().size(), 2);

    const std::string start = memento_start + R"("attr_":{"ts_":{"cereal_class_version":0,)";
    check_json(NodeTimeMemento(node->timeVec()[0]), start + relative + "}}}");
    check_json(NodeTimeMemento(node->timeVec()[1]), start + none + "}}}");
    check_json(NodeTodayMemento(node->todayVec()[0]), start + relative + "}}}");
    check_json(NodeTodayMemento(node->todayVec()[1]), start + none + "}}}");

    const std::string cron =
        memento_start + R"("attr_":{"cereal_class_version":0,"timeSeries_":{"cereal_class_version":0,)";
    check_json(NodeCronMemento(node->crons()[0]), cron + relative + "}}}");
    check_json(NodeCronMemento(node->crons()[1]), cron + none + "}}}");
}

///
/// @brief Verifies the text and the JSON sent to a client for a relative series of times that reached its end more than
///        24 hours after the start of the suite.
///
ECF_TEST_CASE(test_change_of_a_time_series_sent_to_a_client) {
    // A series that reached its end, more than 24 hours after the start of the suite
    const std::string series  = "+00:00 18:00 06:00 # isValid:false nextTimeSlot/523:00 relativeDuration/522:59:59";
    const std::string members = R"("start_":{"h_":0,"m_":0},"finish_":{"h_":18,"m_":0},"incr_":{"h_":6,"m_":0},)"
                                R"("nextTimeSlot_":{"h_":523,"m_":0},"relativeDuration_":{"duration":"522:59:59"},)"
                                R"("relativeToSuiteStart_":true,"isValid_":false}}})";

    const auto defs = load(checkpoint("time " + series + "\ntoday " + series + "\ncron " + series));
    for (const std::string kind : {"time ", "today ", "cron "}) {
        ECF_CHECK_EQUAL(line_of(*defs, kind), kind + series);
    }

    const auto node         = defs->findAbsNode("/s/t");
    const std::string start = memento_start + R"("attr_":{"ts_":{"cereal_class_version":0,)";
    ECF_REQUIRE_EQUAL(node->timeVec().size(), 1);
    ECF_REQUIRE_EQUAL(node->todayVec().size(), 1);
    ECF_REQUIRE_EQUAL(node->crons().size(), 1);
    check_json(NodeTimeMemento(node->timeVec().front()), start + members);
    check_json(NodeTodayMemento(node->todayVec().front()), start + members);
    check_json(NodeCronMemento(node->crons().front()),
               memento_start + R"("attr_":{"cereal_class_version":0,"timeSeries_":{"cereal_class_version":0,)" +
                   members);
}

///
/// @brief Verifies the text and the JSON sent to a client for a day attribute with its date, from 1400 to 9999.
///
ECF_TEST_CASE(test_change_of_a_day_sent_to_a_client) {
    for (const std::string date : {"1400-Jan-01", "1969-Dec-31", "2016-Feb-29", "9999-Dec-31"}) {
        const std::string line = "day sunday # date:" + date;
        const auto defs        = load(checkpoint(line));
        ECF_REQUIRE_EQUAL(defs->findAbsNode("/s/t")->days().size(), 1);
        ECF_CHECK_EQUAL(line_of(*defs, "day "), line);
        check_json(NodeDayMemento(defs->findAbsNode("/s/t")->days()[0]),
                   memento_start + R"("attr_":{"day_":0,"date_":{"date":")" + date + R"("}}})");
    }
}

///
/// @brief Verifies the text and the JSON sent to a client for a calendar: default values left out, fractions of a
///        second, a negative increment, and the first and last years.
///
ECF_TEST_CASE(test_change_of_a_calendar_sent_to_a_client) {
    struct Sample
    {
        std::string description;
        std::string calendar;
        std::string members;
    };
    const std::vector<Sample> samples{
        {"the values that are not written, because they are equal to the default ones",
         "initTime:2012-Jul-16 16:19:35 suiteTime:2012-Jul-16 16:19:35 duration:00:00:00"
         " initLocalTime:2012-Jul-16 16:19:35 lastTime:2012-Jul-16 16:19:35 calendarIncrement:00:01:00",
         R"("initTime_":{"ptime":"2012-Jul-16 16:19:35"})"},
        {"different values, with fractions of a second",
         "initTime:2012-Jul-16 16:19:35.000001 suiteTime:2012-Jul-16 16:19:35.500000 duration:9743:35:07.001082"
         " initLocalTime:1969-Dec-31 23:59:59.999999 lastTime:2016-Feb-29 00:00:00 calendarIncrement:00:00:01"
         " dayChanged:1",
         R"("initTime_":{"ptime":"2012-Jul-16 16:19:35.000001"},"suiteTime_":{"ptime":"2012-Jul-16 16:19:35.500000"},)"
         R"("initLocalTime_":{"ptime":"1969-Dec-31 23:59:59.999999"},"lastTime_":{"ptime":"2016-Feb-29 00:00:00"},)"
         R"("dayChanged_":true,"duration_":{"duration":"9743:35:07.001082"},"increment_":{"duration":"00:00:01"})"},
        {"a negative increment",
         "initTime:2012-Jul-16 16:19:35 suiteTime:2012-Jul-16 16:19:35 duration:00:00:00"
         " initLocalTime:2012-Jul-16 16:19:35 lastTime:2012-Jul-16 16:19:35 calendarIncrement:-00:01:30",
         R"("initTime_":{"ptime":"2012-Jul-16 16:19:35"},"increment_":{"duration":"-00:01:30"})"},
        {"the first and the last years",
         "initTime:1400-Jan-01 00:00:00 suiteTime:9999-Dec-31 23:59:59 duration:00:00:00"
         " initLocalTime:1400-Jan-01 00:00:00 lastTime:9999-Dec-31 23:59:59.999999 calendarIncrement:00:01:00",
         R"("initTime_":{"ptime":"1400-Jan-01 00:00:00"},"suiteTime_":{"ptime":"9999-Dec-31 23:59:59"},)"
         R"("lastTime_":{"ptime":"9999-Dec-31 23:59:59.999999"})"},
    };
    for (const auto& s : samples) {
        ECF_TEST_CONTEXT(s.description) {
            const auto defs = load(checkpoint("", "state:queued", s.calendar));
            ECF_CHECK_EQUAL(line_of(*defs, "calendar "), "calendar " + s.calendar);
            check_json(SuiteCalendarMemento(defs->findSuite("s")->calendar()),
                       memento_start + R"("cal_":{"cereal_class_version":0,)" + s.members + "}}");
        }
    }
}

///
/// @brief Verifies that the JSON of a calendar is refused when a time is invalid, unset or written in the form used by
///        the repeats, or when a duration is invalid.
///
ECF_TEST_CASE(test_invalid_json_of_a_calendar_is_refused) {
    const std::string start = memento_start + R"("cal_":{"cereal_class_version":0,"initTime_":)";
    const std::string valid = R"({"ptime":"2012-Jul-16 16:19:35"})";
    ECF_REQUIRE(!is_json_refused<SuiteCalendarMemento>(start + valid + "}}"));

    for (const std::string invalid : {R"({"ptime":"not-a-date-time"})",
                                      R"({"ptime":"2012-Feb-30 00:00:00"})",
                                      R"({"ptime":"1399-Dec-31 00:00:00"})",
                                      R"({"ptime":""})",
                                      R"({"ptime":1342455575000000000})",
                                      R"({"time_since_epoch":{"count":1342455575000000000}})"}) {
        ECF_CHECKM(is_json_refused<SuiteCalendarMemento>(start + invalid + "}}"), {invalid, " is accepted"});
    }
    ECF_CHECK(!is_json_refused<SuiteCalendarMemento>(start + valid + R"(,"duration_":{"duration":"01:00:00"}}})"));
    ECF_CHECK(is_json_refused<SuiteCalendarMemento>(start + valid + R"(,"duration_":{"duration":"one"}}})"));
}

///
/// @brief Verifies how the date of a day attribute and the calendar are saved before the suite begins, as text and as
///        JSON, and that they can be read back.
///
ECF_TEST_CASE(test_values_not_yet_set) {
    // The date of a day is unset until the suite begins: it is left out of the JSON, but is written as text, and read
    // back. The calendar is left out of the text, and starts at the present time in the JSON.
    const auto defs = load("suite s\ntask t\nday sunday\nendsuite\n");
    ECF_CHECK_EQUAL(line_of(*defs, "calendar"), "");
    ECF_CHECK_EQUAL(line_of(*defs, "day "), "day sunday # date:not-a-date-time");
    for (auto style : {PrintStyle::MIGRATE, PrintStyle::NET}) {
        const auto reloaded = load(ecf::as_string(*defs, style));
        ECF_CHECK_EQUAL(line_of(*reloaded, "day "), "day sunday # date:not-a-date-time");
    }
    check_json(NodeDayMemento(defs->findAbsNode("/s/t")->days()[0]), memento_start + R"("attr_":{"day_":0}})");

    std::string json;
    ecf::save_as_string(json, *defs);
    ECF_CHECK(json.find("not-a-date-time") == std::string::npos);
    Defs restored;
    ecf::restore_from_string(json, restored);
    ECF_CHECK_EQUAL(line_of(restored, "day "), "day sunday # date:not-a-date-time");
    ECF_CHECK(!line_of(restored, "calendar initTime:").empty());
}

///
/// @brief Verifies that repeats and calendars are saved and read in the same way in every time zone, also for times
///        skipped or repeated when the clocks change.
///
ECF_TEST_CASE(test_saved_forms_do_not_depend_on_the_time_zone) {
    // The times below do not exist, or exist twice, in a zone where the clocks change on these days
    const std::string repeat =
        R"(repeat datetimelist L "20260329T013000" "20261025T013000" "19700101T000000" "20260329T023000" # 1)";
    const std::string json =
        datetimelist_json({"1774747800000000000", "1792891800000000000", "0", "1774751400000000000"}, 1);
    const std::string calendar = "initTime:2026-Mar-29 01:30:00 suiteTime:2026-Oct-25 01:30:00 duration:5040:00:00"
                                 " initLocalTime:2026-Mar-29 02:30:00 lastTime:1970-Jan-01 00:00:00"
                                 " calendarIncrement:00:01:00";
    for (const std::string zone : {"GMT0BST,M3.5.0/1,M10.5.0", "CET-1CEST,M3.5.0,M10.5.0/3", "<+14>-14", "<-12>12"}) {
        const ecf::test::scaffold::WithTestEnvironmentVariable tz("TZ", zone);
        tzset();
        ECF_TEST_CONTEXT("time zone " << zone) {
            const auto defs = load(checkpoint(repeat, "state:queued", calendar));
            ECF_CHECK_EQUAL(line_of(*defs, "repeat "), repeat);
            ECF_CHECK_EQUAL(line_of(*defs, "calendar "), "calendar " + calendar);
            check_json(defs->findAbsNode("/s/t")->repeat(), json);
            ECF_CHECK_EQUAL(line_of(repeat_from_json(json)), repeat);
        }
    }
    tzset();
}

///
/// @brief Verifies that the dates and times of a whole definition reach a client unchanged, both as JSON and as text.
///
ECF_TEST_CASE(test_dates_and_times_in_whole_definitions) {
    // The changes made in a server reach a client as JSON, and the definitions as a whole as text
    const std::string calendar =
        "initTime:2012-Jul-16 16:19:35 suiteTime:2012-Jul-17 16:19:35 duration:24:00:00"
        " initLocalTime:2026-Jul-09 09:11:11 lastTime:2026-Jul-10 09:11:11 calendarIncrement:00:01:00 dayChanged:1";
    const std::string attributes = "repeat datetime T 20260102T000000 20260101T000000 00:-30:00 # 20260101T233000\n"
                                   "time +00:30 # relativeDuration/00:29:59\n"
                                   "day sunday # date:2016-Feb-29";
    const auto server            = load(checkpoint(attributes, "state:complete dur:23:59:59", calendar));

    std::string json;
    ecf::save_as_string(json, *server);
    Defs from_json;
    ecf::restore_from_string(json, from_json);

    const auto from_text = load(ecf::as_string(*server, PrintStyle::NET));

    for (const std::string line : {"repeat datetime T 20260102T000000 20260101T000000 00:-30:00 # 20260101T233000",
                                   "time +00:30 # relativeDuration/00:29:59",
                                   "day sunday # date:2016-Feb-29",
                                   "task t # state:complete dur:23:59:59"}) {
        const std::string start = line.substr(0, line.find(' ') + 1);
        ECF_CHECK_EQUAL(line_of(from_json, start), line);
        ECF_CHECK_EQUAL(line_of(*from_text, start), line);
    }
    ECF_CHECK_EQUAL(line_of(from_json, "calendar "), "calendar " + calendar);
    ECF_CHECK_EQUAL(line_of(*from_text, "calendar "), "calendar " + calendar);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
