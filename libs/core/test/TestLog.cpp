// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecflow/core/File.hpp"
#include "ecflow/core/Log.hpp"
#include "ecflow/core/Pid.hpp"
#include "ecflow/core/Timer.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

void dump_path(const fs::path& path) {
    ECF_TEST_DBG("path = " << path);
    ECF_TEST_DBG("path.root_path(): " << path.root_path());
    ECF_TEST_DBG("path.root_name() : " << path.root_name());
    ECF_TEST_DBG("path.root_directory()  : " << path.root_directory());
    ECF_TEST_DBG("path.relative_path()  : " << path.relative_path());
    ECF_TEST_DBG("path.parent_path()  : " << path.parent_path());
    ECF_TEST_DBG("path.filename()  : " << path.filename());
    ECF_TEST_DBG("path.stem()  : " << path.stem());
    ECF_TEST_DBG("path.extension()  : " << path.extension());
}

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_Log)

static std::string getLogPath() {

    // ECFLOW-712, generate unique name for log file, To allow parallel test
    std::string log_file = "libs/core/test/logfile";
    log_file += Pid::getpid(); // can throw
    log_file += ".txt";
    return File::test_data(log_file, "libs/core");
}

///
/// @brief Verifies that the logging macro accepts six message types, that the function and method accept OTH messages,
///        and that the log file exists afterwards.
///
ECF_TEST_CASE(test_log) {
    std::string path = getLogPath();
    ECF_TEST_DBG("using log file:" << path);

    // delete the log file if it exists.
    fs::remove(path);
    ECF_REQUIREM(!fs::exists(path), {"log file not deleted ", path});

    LogFlusher logFlusher;
    Log::create(path);
    LOG(Log::MSG, "First Message");
    LOG(Log::LOG, "LOG");
    LOG(Log::ERR, "ERROR");
    LOG(Log::WAR, "WARNING");
    LOG(Log::DBG, "DEBUG");
    LOG(Log::OTH, "OTHER");
    log(Log::OTH, "test: void log(Log::LogType,const std::string& message)");

    LOG(Log::OTH, "test: LOG(level,path << path) " << path << " " << path);

    Log::instance()->log(Log::OTH, "OTHER2");

    ECF_CHECKM(fs::exists(path), {"log file ", path, " not created \n"});
}

///
/// @brief Verifies that destroying the flusher leaves ten log lines with the expected first and last messages, and that
///        clearing the log empties the file.
///
ECF_TEST_CASE(test_log_flusher) {
    std::string path = getLogPath();

    ECF_REQUIREM(fs::exists(path), {"log file ", path, " not created by previous test\n"});

    {
        LogFlusher logFlusher;
        LOG(Log::MSG, "Last Message");
    }

    // Load the log file into a vector, of strings, and test content
    std::vector<std::string> lines;
    ECF_REQUIREM(File::splitFileIntoLines(path, lines, true /*IGNORE EMPTY LINE AT THE END*/),
                 {"Failed to open log file", " (", strerror(errno), ")"});
    ECF_REQUIRE(lines.size() != 0);
    ECF_CHECKM(lines.size() == 10, {" Expected 10 lines in log, but found ", lines.size(), "\n"});
    ECF_CHECKM(lines[0].find("First Message") != std::string::npos,
               {"Expected first line to contain 'First Message' but found ", lines[0], "\n"});
    ECF_CHECKM(lines.back().find("Last Message") != std::string::npos,
               {"Expected last line to contain 'Last Message' but found ", lines.back(), "\n"});

    // Clear the log file. Comment out for debugging
    Log::instance()->clear();
    ECF_CHECKM(fs::file_size(path) == 0, "Clear of log file failed\n");

    // Remove the log file. Comment out for debugging
    fs::remove(path);

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that the path of a log created with a relative file name is returned as an absolute path.
///
ECF_TEST_CASE(test_log_path) {
    Log::create("test_log_path.log");

    // make sure path returned is absolute
    std::string path = Log::instance()->path();
    ECF_REQUIREM(path[0] == '/', {"Expected absolute paths for log file but found ", path});

    // Remove the log file. Comment out for debugging
    fs::remove(path);

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that the log refuses a new path that is empty, in a missing directory, or that is itself a
///        directory.
///
ECF_TEST_CASE(test_log_new_path_errors) {
    // delete the log file if it exists.
    std::string path = getLogPath();
    fs::remove(path);

    // create a now log file.
    Log::create(path);
    LOG(Log::MSG, "First Message");
    LOG(Log::LOG, "LOG");

    // Specify bad paths for new log file
    // First test empty path throws
    ECF_REQUIRE_THROW(Log::instance()->new_path(""), std::runtime_error);

    // If a path is specified make sure parent directory exists
    fs::path current_path = fs::current_path();
    std::string path2     = current_path.string();
    path2 += "/a/made/up/path/fred.log";
    ECF_REQUIRE_THROW(Log::instance()->new_path(path2), std::runtime_error);

    // Make sure path does not correspond to a directory
    ECF_REQUIRE_THROW(Log::instance()->new_path(current_path.parent_path().string()), std::runtime_error);

    // fs::path valid_path = getLogPath();
    // dump_path(valid_path);

    // Remove the log file. Comment out for debugging
    fs::remove(Log::instance()->path());

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that a new log path, relative or a plain file name, is accepted, and that its file is created only
///        when the first message is logged.
///
ECF_TEST_CASE(test_log_new_path) {
    // delete the log file if it exists.
    std::string path = getLogPath();
    fs::remove(path);

    // create a new log file.
    Log::create(path);
    ECF_CHECKM(fs::exists(Log::instance()->path()),
               "Log file should be created after explicit call to Log::create()\n");
    LOG(Log::LOG, "LOG");
    fs::remove(Log::instance()->path());

    // Specify a new log path. Path could be a relative path like "test/logfile.log"
    std::string relative_path = File::test_data("libs/core/test/logfile.log", "libs/core");

    ECF_REQUIRE_NO_THROW(Log::instance()->new_path(relative_path));
    ECF_CHECKM(!fs::exists(Log::instance()->path()),
               "Log file should *NOT* be created until first message is logged\n");
    LOG(Log::LOG, "LOG");
    ECF_CHECKM(fs::exists(Log::instance()->path()), "Log file should be created after first message is logged\n");
    fs::remove(Log::instance()->path());

    // Specify a new log path. This time we just specify a file name, without a path.
    ECF_REQUIRE_NO_THROW(Log::instance()->new_path("testlog.log"));
    ECF_CHECKM(!fs::exists(Log::instance()->path()), "Log file should not be created until first message is logged\n");
    // File not created until a message is logged
    LOG(Log::LOG, "LOG");
    ECF_CHECKM(fs::exists(Log::instance()->path()), "Log file should be created after first message is logged\n");

    fs::remove(Log::instance()->path());

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that a non-negative request returns the requested number of log lines up to the available count, and
///        that requesting the entire log returns every message.
///
ECF_TEST_CASE(test_get_last_n_lines_from_log) {
    // delete the log file if it exists.
    std::string path = getLogPath();
    fs::remove(path);
    ECF_REQUIREM(!fs::exists(path), {"log file not deleted ", path});

    // Create the log file;
    Log::create(path);
    ECF_CHECKM(fs::exists(path), {"log file ", path, " not created \n"});

    // Log file should be empty
    const int NO_OF_LINES_IN_LOG_FILE = 200;
    {
        for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; i++) {
            std::string line = Log::instance()->contents(i);
            ECF_CHECKM(line.empty(), {"Expected empty string but found\n", line});
        }
    }

    // Populate the log file
    std::string msg = "This is message ";
    for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; ++i) {
        LOG(Log::MSG, msg << i);
    }

    // Now check, getting the lines
    {
        std::string line = Log::instance()->contents(0);
        ECF_CHECKM(line.empty(), {"Expected empty string but found\n", line});
    }
    {
        // Check we get back the number of line requested
        for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; i++) {
            std::string lines = Log::instance()->contents(i);
            int newlineCount  = std::count(lines.begin(), lines.end(), '\n');
            ECF_CHECKM(i == newlineCount, {"expected to  ", i, " newlines but found ", newlineCount});
        }
    }
    {
        // Check we get back *ALL* lines requested
        std::string lines = Log::instance()->contents(NO_OF_LINES_IN_LOG_FILE);
        for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; i++) {
            std::string expected = MESSAGE(msg << i);
            ECF_CHECKM(lines.find(expected) != std::string::npos, {"expected to find ", expected, " in the log file"});
        }
    }

    {
        // Request more than is available, should only get back what is there
        std::string lines = Log::instance()->contents(NO_OF_LINES_IN_LOG_FILE * 2);
        int newlineCount  = std::count(lines.begin(), lines.end(), '\n');
        ECF_CHECKM(NO_OF_LINES_IN_LOG_FILE == newlineCount,
                   {"expected ", NO_OF_LINES_IN_LOG_FILE, " newlines but found ", newlineCount});
    }

    fs::remove(Log::instance()->path());

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that a negative count returns that number of lines from the start of the log, and never more than
///        the log holds.
///
ECF_TEST_CASE(test_get_first_n_lines_from_log) {
    // delete the log file if it exists.
    std::string path = getLogPath();
    fs::remove(path);
    ECF_REQUIREM(!fs::exists(path), {"log file not deleted ", path, " not created \n"});

    // Create the log file;
    Log::create(path);
    ECF_CHECKM(fs::exists(path), {"log file ", path, " not created \n"});

    // Populate the log file
    const int NO_OF_LINES_IN_LOG_FILE = 200;
    std::string msg                   = "This is message ";
    for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; ++i) {
        LOG(Log::MSG, msg << i);
    }

    // Now check, getting the lines
    {
        // Get the first line
        std::string line     = Log::instance()->contents(-1);
        std::string expected = msg + "0";
        ECF_CHECKM(line.find(expected) != std::string::npos, {"Expected '", expected, "' but found\n", line});
    }
    {
        // Get the first & second line
        std::string line      = Log::instance()->contents(-2);
        std::string expected0 = msg + "0";
        std::string expected1 = msg + "1";
        ECF_CHECKM(line.find(expected0) != std::string::npos, {"Expected '", expected0, "' but found\n", line});
        ECF_CHECKM(line.find(expected1) != std::string::npos, {"Expected '", expected1, "' but found\n", line});
    }
    {
        // Check we get back the number of line requested
        for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; i++) {
            std::string lines = Log::instance()->contents(-i);
            int newlineCount  = std::count(lines.begin(), lines.end(), '\n');
            ECF_CHECKM(i == newlineCount, {"expected to  ", i, " newlines but found ", newlineCount});
        }
    }
    {
        std::string lines = Log::instance()->contents(-NO_OF_LINES_IN_LOG_FILE);
        for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; i++) {
            std::string expected = MESSAGE(msg << i);
            ECF_CHECKM(lines.find(expected) != std::string::npos, {"Expected '", expected, "' but found for i ", i});
        }
    }

    {
        // Request more than is available, should only get back what is there
        std::string lines = Log::instance()->contents(-NO_OF_LINES_IN_LOG_FILE * 2);
        int newlineCount  = std::count(lines.begin(), lines.end(), '\n');
        ECF_CHECKM(NO_OF_LINES_IN_LOG_FILE == newlineCount,
                   {"expected ", NO_OF_LINES_IN_LOG_FILE, " newlines but found ", newlineCount});
    }

    fs::remove(Log::instance()->path());

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();
}

///
/// @brief Verifies that there are seven log types, and that EXT is one of them.
///
ECF_TEST_CASE(test_log_types_include_ext) {
    std::vector<std::string> types;
    Log::get_log_types(types);
    ECF_CHECK_EQUAL(types.size(), 7u);
    ECF_CHECK(std::find(types.begin(), types.end(), "EXT") != types.end());
}

///
/// @brief Verifies that an EXT record has its own time stamp instead of the cached one, and that the next MSG record
///        still uses the cached one.
///
ECF_TEST_CASE(test_log_ext_record_carries_the_current_time_and_keeps_the_cached_time_stamp) {
    std::string path = getLogPath();
    ECF_TEST_DBG("using log file:" << path);

    fs::remove(path);
    ECF_REQUIREM(!fs::exists(path), {"log file not deleted ", path});
    Log::create(path);

    // The time stamp of a request, reused by the MSG, LOG and OTH records that follow; set in the past, so that it
    // differs from the current time without depending on the clock
    const std::string cached = "[00:00:00 1.1.2000] ";
    Log::instance()->cache_time_stamp(cached);

    LOG(Log::EXT, "extra information");
    ECF_CHECK_EQUAL(Log::instance()->get_cached_time_stamp(), cached);

    LOG(Log::MSG, "request");
    Log::instance()->flush_only();

    std::vector<std::string> lines;
    ECF_REQUIRE(File::splitFileIntoLines(path, lines));
    ECF_REQUIRE_GE(lines.size(), 2u);
    const auto& ext = lines[lines.size() - 2];
    // The EXT record carries the current time, not the cached one
    const std::regex record(R"(EXT:\[\d{2}:\d{2}:\d{2} \d{1,2}\.\d{1,2}\.\d{4}\] extra information)");
    ECF_CHECKM(std::regex_match(ext, record), {"unexpected EXT record: ", ext});
    ECF_CHECKM(ext.find(cached) == std::string::npos, {"EXT record with the cached time stamp: ", ext});
    ECF_CHECK_EQUAL(lines.back(), "MSG:" + cached + "request");

    fs::remove(path);
    Log::destroy();
}

///
/// @brief Verifies that 100 requests for the last line of a 20000-line log each return non-empty text, without checking
///        the time taken.
///
ECF_TEST_CASE(test_get_log_timing) {
    // *************************************************************************************
    // This test was used with *DIFFERENT* implementations for Log::instance()->contents(1)
    // What is shows, is that for optimal performance we should *NOT* load the entire log file
    // This can be several giga bytes.
    // **************************************************************************************

    // delete the log file if it exists.
    std::string path = getLogPath();
    fs::remove(getLogPath());
    ECF_REQUIREM(!fs::exists(path), {"log file not deleted ", path, " not created \n"});

    // Create the log file;
    Log::create(path);
    ECF_CHECKM(fs::exists(path), {"log file ", path, " not created \n"});

    // Populate the log file
    const int NO_OF_LINES_IN_LOG_FILE = 20000;
    std::string msg                   = "This is message ";
    for (int i = 0; i < NO_OF_LINES_IN_LOG_FILE; ++i) {
        LOG(Log::MSG, msg << i);
    }

    DurationTimer timer;

    {
        const int LOOP = 100;
        for (int i = 0; i < LOOP; i++) {
            std::string lines = Log::instance()->contents(1);
            ECF_CHECKM(!lines.empty(), "expected entry");
        }
    }

    fs::remove(Log::instance()->path());

    // Explicitly destroy log. To keep valgrind happy
    Log::destroy();

#if PRINT_TIMING_RESULTS
    ECF_TEST_DBG(timer.duration() << "s\n");
#endif
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
