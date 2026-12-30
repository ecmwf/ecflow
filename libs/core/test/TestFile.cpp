// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>

#include "ecflow/core/Converter.hpp"
#include "ecflow/core/Environment.hpp"
#include "ecflow/core/File.hpp"
#include "ecflow/core/NodePath.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

using namespace ecf;

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_File)

///
/// @brief Verifies that a file is split into the correct number of lines, whether or not the last line ends with a
///        newline.
///
ECF_TEST_CASE(test_splitFileIntoLines) {
    // This is sanity test for splitFileIntoLines used extensively

    std::string path = File::test_data("libs/core/test/data/test_splitFileIntoLines.txt", "libs/core");

    std::string theText = "This is a test string";
    {
        {
            std::ofstream file_with_one_line(path.c_str());
            file_with_one_line << theText;
        }

        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == 1, {" Expected 1 line but found ", lines.size()});

        fs::remove(path); // Remove the file. Comment out for debugging
    }

    {
        {
            std::ofstream file_with_one_line(path.c_str());
            file_with_one_line << theText << "\n"; // addition of '/n' , should still be one line
        }

        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == 1, {" Expected 1 line but found ", lines.size()});

        fs::remove(path); // Remove the file. Comment out for debugging
    }

    {
        {
            std::ofstream file_with_two_line(path.c_str());
            file_with_two_line << theText << "\n";
            file_with_two_line << theText;
        }

        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == 2, {" Expected 2 line but found ", lines.size()});

        fs::remove(path); // Remove the file. Comment out for debugging
    }

    {
        {
            std::ofstream file_with_three_line(path.c_str());
            file_with_three_line << theText << "\n";
            file_with_three_line << theText << "\n";
            file_with_three_line << theText;
        }

        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == 3, {" Expected 3 line but found ", lines.size()});

        fs::remove(path); // Remove the file. Comment out for debugging
    }

    {
        {
            std::ofstream file_with_three_line(path.c_str());
            file_with_three_line << theText << "\n";
            file_with_three_line << theText << "\n";
            file_with_three_line << theText << "\n";
        }

        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == 3, {" Expected 3 line but found ", lines.size()});

        fs::remove(path); // Remove the file. Comment out for debugging
    }
}

///
/// @brief Verifies that splitting a file into lines keeps the empty lines by default, and skips them on request.
///
ECF_TEST_CASE(test_file_tokenizer) {
    std::string path = File::test_data("libs/core/test/data/test_file_tokenizer.txt", "libs/core");

    size_t linesWithText = 100;
    std::string theText  = "This is a test string";
    {
        std::ofstream file(path.c_str());
        for (size_t i = 0; i < linesWithText; i++) {
            if (i % 2 == 0) {
                file << "\n"; // 51 empty lines
            }
            file << theText << "\n"; // 100  text lines
        }
    }
    {
        std::vector<std::string> lines;
        ECF_CHECKM(File::splitFileIntoLines(path, lines, true /*ignore empty lines*/),
                   {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == linesWithText, {"Expected ", linesWithText, " but found ", lines.size()});
        ECF_CHECKM(lines[0] == theText, {"Expected '", theText, "' but found ", lines[0]});
        ECF_CHECKM(lines[linesWithText - 1] == theText,
                   {"Expected '", theText, "' but found ", lines[linesWithText - 1]});

        lines.clear();
        size_t totalLines = 151;
        ECF_CHECKM(File::splitFileIntoLines(path, lines), {" Failed to open file ", path, " (", strerror(errno), ")"});
        ECF_CHECKM(lines.size() == totalLines - 1, {"Expected ", totalLines - 1, " but found ", lines.size()});
        ECF_CHECKM(lines[0] == "", {"Expected empty string  but found ", lines[0]});
        ECF_CHECKM(lines[1] == theText, {"Expected '", theText, "' but found ", lines[1]});
        ECF_CHECKM(lines[2] == theText, {"Expected '", theText, "' but found ", lines[2]});
        ECF_CHECKM(lines[3] == "", {"Expected empty string  but found ", lines[3]});
    }

    // Remove the file. Comment out for debugging
    fs::remove(path);
}

///
/// @brief Verifies that a backward search finds the script of a node under the root path, dropping the leading parts of
///        the node path one by one.
///
ECF_TEST_CASE(test_file_backwardSearch) {
    std::string nodePath = "dir0/dir1/dir2/dir3/dir4/dir5";
    std::string rootPath = File::test_data("libs/core/test/data", "libs/core");
    std::string expected = File::test_data("libs/core/test/data/", "libs/core") + nodePath;

    std::string path = rootPath;
    std::string dir  = "dir";
    for (int i = 0; i < 6; i++) {
        path += "/" + dir + ecf::convert_to<std::string>(i);
    }
    // Should have test/data/dir0/dir1/dir3/dir3/dir4/dir5
    //         or  libs/core/test/data/dir0/dir1/dir3/dir3/dir4/dir5
    ECF_REQUIREM(path == expected, {" Error expected ", expected, " but found ", path});

    // Create the missing directories
    ECF_REQUIREM(File::createDirectories(path), "Failed to create dirs");

    // Create a file in each of the directories. See Page 21 SMS User Guide.
    std::vector<std::string> fileContents;
    fileContents.emplace_back("something");
    std::vector<std::string> nodePathTokens;
    ecf::node::split_path(nodePath, nodePathTokens);
    while (nodePathTokens.size() > 0) {

        // Reconstitute the path
        std::string path         = ecf::node::create_node_path(nodePathTokens);
        std::string combinedPath = rootPath + path;

        ECF_REQUIREM(File::createDirectories(combinedPath), {"Failed to create dirs ", combinedPath});

        combinedPath += File::ECF_EXTN(); // .ecf, .man , etc

        std::string errorMsg;
        ECF_REQUIREM(File::create(combinedPath, fileContents, errorMsg),
                     {"Failed to create ", combinedPath, " because ", errorMsg});

        nodePathTokens.erase(nodePathTokens.begin()); // consume first path token
    }

    // Now do a backward search for them
    int filesFound = 0;
    for (int i = 0; i < 6; i++) {
        std::string theFile = File::backwardSearch(rootPath, nodePath, File::ECF_EXTN());
        ECF_CHECKM(!theFile.empty(),
                   {i, ": Failed to find dir5.ecf with rootPath ", rootPath, " and node path ", nodePath});
        if (!theFile.empty()) {
            filesFound++;
            fs::remove(theFile); // remove it so we do not find it again.
        }
    }
    // Expect the following files to be found:
    //	test/data/dir0/dir1/dir2/dir3/dir4/dir5.ecf
    //	test/data/dir1/dir2/dir3/dir4/dir5.ecf
    //	test/data/dir2/dir3/dir4/dir5.ecf
    //	test/data/dir3/dir4/dir5.ecf
    //	test/data/dir4/dir5.ecf
    //	test/data/dir5.ecf
    ECF_CHECKM(filesFound == 6, {" expect to find 6 files but found ", filesFound});

    // Remove the test dir. Comment out for debugging
    for (int i = 0; i < 6; i++) {
        path = rootPath + "/" + dir + ecf::convert_to<std::string>(i);
        ECF_CHECKM(File::removeDir(path), {"Failed to remove dir ", path});
    }
}

///
/// @brief Verifies that a forward search finds the script of a task under the root path, dropping the parts of the node
///        path nearest to the task one by one.
///
ECF_TEST_CASE(test_file_forwardSearch) {
    std::string dir_path = "/dir0/dir1/dir2/dir3/dir4";
    std::string nodePath = dir_path + "/task";
    std::string rootPath = File::test_data("libs/core/test/data", "libs/core");
    std::string expected = File::test_data("libs/core/test/data", "libs/core") + nodePath;

    std::string path = rootPath;
    std::string dir  = "dir";
    for (int i = 0; i < 6; i++) {
        if (i == 5) {
            path += "/task";
        }
        else {
            path += "/" + dir + ecf::convert_to<std::string>(i);
        }
    }
    // Should have test/data/dir0/dir1/dir3/dir3/dir4/task
    //         or  libs/core/test/data/dir0/dir1/dir3/dir3/dir4/task
    ECF_REQUIREM(path == expected, {" Error expected ", expected, " but found ", path});

    std::string combined_dir_path = rootPath + dir_path;
    ECF_REQUIREM(File::createDirectories(combined_dir_path), {"Failed to create dirs", combined_dir_path});

    std::vector<std::string> fileContents;
    fileContents.emplace_back("something");
    std::vector<std::string> nodePathTokens;
    ecf::node::split_path(nodePath, nodePathTokens);
    while (nodePathTokens.size() > 0) {

        std::string path = ecf::node::create_node_path(nodePathTokens);

        std::string combinedPath = rootPath + path + File::ECF_EXTN(); // .ecf, .man , etc

        std::string errorMsg;
        ECF_REQUIREM(File::create(combinedPath, fileContents, errorMsg),
                     {"Failed to create ", combinedPath, " because ", errorMsg});

        // Preserve the last token, i.e task
        if (nodePathTokens.size() >= 2) {
            nodePathTokens.erase(nodePathTokens.begin() + nodePathTokens.size() -
                                 2); // consume one from last path token
        }
        else {
            nodePathTokens.erase(nodePathTokens.begin());
        }
    }
    ECF_REQUIREM(nodePathTokens.empty(), "Expected nodePathTokens vec to be empty");

    // Now do a forward search for them:
    // Expect the following files to be found:
    //   test/data/dir0/dir1/dir2/dir3/dir4/task.ecf
    //   test/data/dir0/dir1/dir2/dir3/task.ecf
    //   test/data/dir0/dir1/dir2/task.ecf
    //   test/data/dir0/dir1/task.ecf
    //   test/data/dir0/task.ecf
    //   test/data/task.ecf
    int filesFound = 0;
    for (int i = 0; i < 6; i++) {
        ECF_REQUIREM(i >= 0, "Dummy to debug on macos");
        std::string theFile = File::forwardSearch(rootPath, nodePath, File::ECF_EXTN());
        ECF_CHECKM(!theFile.empty(),
                   {i, ": Failed to find task.ecf with rootPath ", rootPath, " and node path ", nodePath});
        if (!theFile.empty()) {
            filesFound++;
            fs::remove(theFile); // *remove* so we do not find it again
        }
    }
    ECF_CHECKM(filesFound == 6, {" expect to find 6 files but found ", filesFound});

    // Remove the test dir0. Comment out for debugging
    ECF_CHECKM(File::removeDir(rootPath + "/dir0"), {"Failed to remove dir ", rootPath + "/dir0"});
}

///
/// @brief Verifies that missing directories are created for a directory path and for a file path, and that repeating
///        the request succeeds.
///
ECF_TEST_CASE(test_create_missing_directories) {
    // This test FAIL's randomly on the cray in BATCH mode, but passes in interactive mode.
    if (ecf::environment::has("ECFLOW_CRAY_BATCH")) {
        ECF_TEST_DBG("Test skipped until HPC team can  fix File::createMissingDirectories.(like mkdir -p)");
        return;
    }

    std::string nodePath = "dir0/dir1/dir2/dir3/dir4/dir5";
    std::string rootPath = File::test_data("libs/core/test/data", "libs/core");
    std::string expected = File::test_data("libs/core/test/data/", "libs/core") + nodePath;

    std::string dir_remove = rootPath + "/dir0";
    {
        // Test basics first, expect "libs/core/test/data/dir0/dir1/dir2/dir3/dir4/dir5" to be created
        ECF_CHECKM(File::createMissingDirectories(expected), {expected, " expected directories to be created"});
        ECF_CHECKM(fs::exists(expected), {expected, " directory not created"});

        // remove the directory
        ECF_CHECKM(File::removeDir(dir_remove), {"Failed to remove dir ", dir_remove});
    }
    {
        // Test "libs/core/test/data/dir0/dir1/dir2/dir3/dir4/dir5/fred.ecf" to be created
        std::string dir_with_file = expected + "/fred.ecf";
        ECF_CHECKM(File::createMissingDirectories(dir_with_file), {"Expected '", dir_with_file, "' to be created"});
        ECF_CHECKM(fs::exists(expected), {expected, " directory not created"});

        // remove the directory
        ECF_CHECKM(File::removeDir(dir_remove), {"Failed to remove dir ", dir_remove});
    }

    {
        // Create directories twice. Need to minimise call to fstat
        ECF_CHECKM(File::createMissingDirectories(expected), "expected file to be created");
        ECF_CHECKM(File::createMissingDirectories(expected), "expected file to be created");
        ECF_CHECKM(fs::exists(expected), {expected, " directory not created"});

        // remove the directory
        ECF_CHECKM(File::removeDir(dir_remove), {"Failed to remove dir ", dir_remove});
    }

    {
        // Create directories twice. Need to minimise call to fstat
        std::string dir_with_file = expected + "/fred.ecf";
        ECF_CHECKM(File::createMissingDirectories(dir_with_file), "expected file to be created");
        ECF_CHECKM(File::createMissingDirectories(dir_with_file), "expected file to be created");
        ECF_CHECKM(fs::exists(expected), {expected, " directory not created"});

        // remove the directory
        ECF_CHECKM(File::removeDir(dir_remove), {"Failed to remove dir ", dir_remove});
    }
}

///
/// @brief Verifies that the last lines of a file are returned as requested, with all lines when too many are requested,
///        and none for an empty file or a count below one.
///
ECF_TEST_CASE(test_get_last_lines_of_a_file) {
    std::string path = File::test_data("libs/core/test/data/test_get_last_lines_of_a_file.txt", "libs/core");
    std::string last_100_lines;
    size_t no_of_lines = 100;
    { // create file with 100 lines 0-99
        std::ostringstream ss;
        std::ofstream file(path.c_str());
        for (size_t i = 0; i < no_of_lines; i++) {
            file << i << ": the line\n";
            ss << i << ": the line\n";
        }
        last_100_lines = ss.str();
    }
    { // get negative lines
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, -1, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }
    { // get no lines
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 0, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }
    { // get the last line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 1, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "99: the line\n", {"Expected '99: the line\n' but found ", last_lines});
    }
    { // get the last 2 line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 2, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "98: the line\n99: the line\n", {"Expected last 2 lines but got ", last_lines});
    }
    { // get the last 100 line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, no_of_lines, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == last_100_lines, {"Expected last ", no_of_lines, " lines but got ", last_lines});
    }
    { // get the last 1000 line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 1000, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == last_100_lines, {"Expected last ", no_of_lines, " lines but got ", last_lines});
    }

    fs::remove(path); // Remove the file. Comment out for debugging

    // ===================================================================================
    // Now check empty file
    // ===================================================================================
    {
        std::ofstream file(path.c_str()); // create empty file
        ECF_REQUIREM(file.good(), "failed");
    }

    { // get no lines ?
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 0, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }
    { // get the last line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 1, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }
    { // get the last 2 line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, 2, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }
    { // get the last 100 line only
        std::string error_msg;
        std::string last_lines = File::get_last_n_lines(path, no_of_lines, error_msg);
        ECF_REQUIREM(error_msg.empty(), {"Expected no failure but got ", error_msg});
        ECF_REQUIREM(last_lines == "", {"Expected '' but found ", last_lines});
    }

    fs::remove(path); // Remove the file. Comment out for debugging
}

///
/// @brief Verifies that a directory entry and its path give the same file size and last write time, for each file of
///        the current directory.
///
ECF_TEST_CASE(test_directory_traversal) {
    int regular_file = 0;
    //    int directory    = 0;
    //    int symlink      = 0;
    //    int other        = 0;

    for (auto& entry : fs::directory_iterator(fs::current_path())) {
        if (is_regular_file(entry)) {
            regular_file++;
        }
        if (is_regular_file(entry)) {
            std::uintmax_t entry_size = fs::file_size(entry);
            std::uintmax_t path_size  = fs::file_size(entry.path());
            ECF_REQUIREM(entry_size == path_size,
                         {"Directory entry file size ", entry_size, " not the same as entry.path() ", path_size});
            ECF_REQUIREM(fs::last_write_time(entry) == fs::last_write_time(entry.path()),
                         "Directory entry last write time, not the same as entry.path()");
        }
    }
    ECF_REQUIREM(regular_file > 0, "Expected some files in directory");
}

///
/// @brief Verifies that the search for files by extension finds the expected number of password files and of white list
///        files.
///
ECF_TEST_CASE(test_get_all_files_by_extension) {
    {
        std::string rootPath = File::test_data("libs/core/test/data/badPasswdFiles", "libs/core");
        std::vector<fs::path> vec;
        File::find_files_with_extn(rootPath, ".passwd", vec);
        ECF_REQUIREM(vec.size() == 6, {"Expected 6 files in directory ", rootPath});
    }
    {
        std::string rootPath = File::test_data("libs/core/test/data/badWhiteListFiles", "libs/core");
        std::vector<fs::path> vec;
        File::find_files_with_extn(rootPath, ".lists", vec);
        ECF_REQUIREM(vec.size() == 7, {"Expected 7 files in directory ", rootPath});
    }
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
