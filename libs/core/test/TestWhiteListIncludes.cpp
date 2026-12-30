// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <fstream>
#include <string>
#include <vector>

#include "ecflow/core/Filesystem.hpp"
#include "ecflow/core/WhiteListFile.hpp"
#include "ecflow/test/scaffold/Naming.hpp"
#include "ecflow/test/scaffold/UnitTest.hpp"

namespace {

class Directory {
public:
    explicit Directory(fs::path location)
        : location_{std::move(location)} {
        ECF_TEST_DBG("Created working directory at: " << location_.string());
    }

    Directory(const Directory&)            = delete;
    Directory& operator=(const Directory&) = delete;
    Directory(Directory&&)                 = delete;
    Directory& operator=(Directory&&)      = delete;

    ~Directory() {
        fs::remove_all(location_);
        ECF_TEST_DBG("Removed working directory at: " << location_.string());
    }

    [[nodiscard]] const fs::path& path() const { return location_; }

private:
    fs::path location_;
};

class File {
public:
    ///
    /// @brief Takes ownership of a file, which is removed on destruction.
    ///
    /// @param[in] location The path of the file, which exists
    /// @throws ecf::test::Abort if there is no regular file at @p location
    ///
    explicit File(fs::path location)
        : location_{std::move(location)} {
        ECF_REQUIREM(fs::is_regular_file(location_), {"There is no regular file at ", location_});
        ECF_TEST_DBG("Created file: " << location_);
    }

    File(const File&)                = delete;
    File& operator=(const File&)     = delete;
    File(File&&) noexcept            = default;
    File& operator=(File&&) noexcept = default;

    ~File() {
        fs::remove(location_);
        ECF_TEST_DBG("Removed file: " << location_);
    }

    [[nodiscard]] const fs::path& path() const { return location_; }

private:
    fs::path location_;
};

class SpecificFileLocation {
public:
    explicit SpecificFileLocation(const std::string& name, const Directory& cwd)
        : SpecificFileLocation(name, cwd.path()) {}

    explicit SpecificFileLocation(const std::string& name, const fs::path& location)
        : path_{location / name} {}

    constexpr const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class MakeTestFile {
public:
    explicit MakeTestFile()
        : location_{},
          content_{} {}

    MakeTestFile(const MakeTestFile&)                = delete;
    MakeTestFile& operator=(const MakeTestFile&)     = delete;
    MakeTestFile(MakeTestFile&&) noexcept            = delete;
    MakeTestFile& operator=(MakeTestFile&&) noexcept = delete;

    ~MakeTestFile() = default;

    MakeTestFile& with(const SpecificFileLocation& location) {
        location_ = location.path();
        return *this;
    }

    MakeTestFile& with(const char* content) {
        content_ = content;
        return *this;
    }

    template <typename Content>
    MakeTestFile& with(const Content& content) {
        content_ = content.data();
        return *this;
    }

    [[nodiscard]] File create() const {
        { // Caution: We assume that existing test files can be overwritten
            std::ofstream os(location_.string(), std::ios::out | std::ios::trunc);
            os << content_;
        }

        // Now that the file actually exists, we update the location to the canonical path
        auto actual_location = fs::canonical(location_);

        return File{actual_location};
    }

private:
    fs::path location_;
    std::string content_;
};

} // namespace

ECF_TEST_SUITE(U_Core)

ECF_TEST_SUITE(T_WhiteListIncludes)

///
/// @brief Verifies that a white list applies the entries of an included file together with its own.
///
ECF_TEST_CASE(test_parse_whitelist_file_with_single_include) {
    auto included = MakeTestFile()
                        .with(SpecificFileLocation("whitelist.included.txt", fs::current_path()))
                        .with("# This is the included whitelist file\n"
                              "\n"
                              "i # comment\n"
                              "j /j\n"
                              "-k\n"
                              "\n")
                        .create();

    auto main = MakeTestFile()
                    .with(SpecificFileLocation("whitelist.main.txt", fs::current_path()))
                    .with("5.0.0 # comment"
                          "# This is the main whitelist file\n"
                          "\n"
                          "a\n"
                          "b /b\n"
                          "\n"
                          "#include <whitelist.included.txt>\n"
                          "\n"
                          "-z /z\n")
                    .create();

    WhiteListFile wl;

    std::string error;
    auto loaded = wl.load(main.path().c_str(), error);

    ECF_CHECK(loaded);
    ECF_CHECK(error.empty());

    ECF_CHECK(wl.verify_read_access("a"));
    ECF_CHECK(wl.verify_write_access("a"));
    ECF_CHECK(wl.verify_read_access("a", "/any/path"));
    ECF_CHECK(wl.verify_write_access("a", "/any/path"));

    ECF_CHECK(wl.verify_read_access("b"));
    ECF_CHECK(!wl.verify_write_access("b"));
    ECF_CHECK(wl.verify_read_access("b", "/b"));
    ECF_CHECK(wl.verify_write_access("b", "/b"));
    ECF_CHECK(!wl.verify_read_access("b", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("b", "/any/path"));

    ECF_CHECK(wl.verify_read_access("i"));
    ECF_CHECK(wl.verify_write_access("i"));
    ECF_CHECK(wl.verify_read_access("i", "/any/path"));
    ECF_CHECK(wl.verify_write_access("i", "/any/path"));

    ECF_CHECK(wl.verify_read_access("j"));
    ECF_CHECK(!wl.verify_write_access("j"));
    ECF_CHECK(wl.verify_read_access("j", "/j"));
    ECF_CHECK(wl.verify_write_access("j", "/j"));
    ECF_CHECK(!wl.verify_read_access("j", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("j", "/any/path"));

    ECF_CHECK(wl.verify_read_access("k"));
    ECF_CHECK(!wl.verify_write_access("k"));
    ECF_CHECK(wl.verify_read_access("k", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("k", "/any/path"));

    ECF_CHECK(wl.verify_read_access("z"));
    ECF_CHECK(!wl.verify_write_access("z"));
    ECF_CHECK(wl.verify_read_access("z", "/z"));
    ECF_CHECK(!wl.verify_write_access("z", "/z"));
    ECF_CHECK(!wl.verify_read_access("z", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("z", "/any/path"));
}

///
/// @brief Verifies that a white list applies the entries of three included files together with its own.
///
ECF_TEST_CASE(test_parse_whitelist_file_with_multiple_include) {
    auto i = MakeTestFile()
                 .with(SpecificFileLocation("whitelist.i.txt", fs::current_path()))
                 .with("# This is an included whitelist file\n"
                       "\n"
                       "i # comment\n")
                 .create();

    auto j = MakeTestFile()
                 .with(SpecificFileLocation("whitelist.j.txt", fs::current_path()))
                 .with("# This is an included whitelist file\n"
                       "\n"
                       "j /j\n")
                 .create();

    auto k = MakeTestFile()
                 .with(SpecificFileLocation("whitelist.k.txt", fs::current_path()))
                 .with("# This is an included whitelist file\n"
                       "\n"
                       "-k\n")
                 .create();

    auto main = MakeTestFile()
                    .with(SpecificFileLocation("whitelist.main.txt", fs::current_path()))
                    .with("5.0.0 # comment"
                          "# This is the main whitelist file\n"
                          "\n"
                          "a\n"
                          "b /b\n"
                          "\n"
                          "#include <whitelist.i.txt>\n"
                          "#include <whitelist.j.txt>\n"
                          "#include <whitelist.k.txt>\n"
                          "\n"
                          "-z /z\n")
                    .create();

    WhiteListFile wl;

    std::string error;
    auto loaded = wl.load(main.path().c_str(), error);

    ECF_CHECK(loaded);
    ECF_CHECK(error.empty());

    ECF_CHECK(wl.verify_read_access("a"));
    ECF_CHECK(wl.verify_write_access("a"));
    ECF_CHECK(wl.verify_read_access("a", "/any/path"));
    ECF_CHECK(wl.verify_write_access("a", "/any/path"));

    ECF_CHECK(wl.verify_read_access("b"));
    ECF_CHECK(!wl.verify_write_access("b"));
    ECF_CHECK(wl.verify_read_access("b", "/b"));
    ECF_CHECK(wl.verify_write_access("b", "/b"));
    ECF_CHECK(!wl.verify_read_access("b", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("b", "/any/path"));

    ECF_CHECK(wl.verify_read_access("i"));
    ECF_CHECK(wl.verify_write_access("i"));
    ECF_CHECK(wl.verify_read_access("i", "/any/path"));
    ECF_CHECK(wl.verify_write_access("i", "/any/path"));

    ECF_CHECK(wl.verify_read_access("j"));
    ECF_CHECK(!wl.verify_write_access("j"));
    ECF_CHECK(wl.verify_read_access("j", "/j"));
    ECF_CHECK(wl.verify_write_access("j", "/j"));
    ECF_CHECK(!wl.verify_read_access("j", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("j", "/any/path"));

    ECF_CHECK(wl.verify_read_access("k"));
    ECF_CHECK(!wl.verify_write_access("k"));
    ECF_CHECK(wl.verify_read_access("k", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("k", "/any/path"));

    ECF_CHECK(wl.verify_read_access("z"));
    ECF_CHECK(!wl.verify_write_access("z"));
    ECF_CHECK(wl.verify_read_access("z", "/z"));
    ECF_CHECK(!wl.verify_write_access("z", "/z"));
    ECF_CHECK(!wl.verify_read_access("z", "/any/path"));
    ECF_CHECK(!wl.verify_write_access("z", "/any/path"));
}

///
/// @brief Verifies that a white list fails to load, with an error message, when it includes a file that does not exist.
///
ECF_TEST_CASE(test_parse_whitelist_file_with_nonexistent_include) {
    auto main = MakeTestFile()
                    .with(SpecificFileLocation("whitelist.main.txt", fs::current_path()))
                    .with("5.0.0 # comment"
                          "# This is the main whitelist file\n"
                          "\n"
                          "a\n"
                          "b /b\n"
                          "\n"
                          "#include <nonexistent.txt>\n"
                          "\n"
                          "-z /z\n")
                    .create();

    WhiteListFile wl;

    std::string error;
    auto loaded = wl.load(main.path().c_str(), error);

    std::cout << " =========> : " << error << std::endl;

    ECF_CHECK(!loaded);
    ECF_CHECK(error.find("Could not open invalid file specified by ECF_LISTS") != std::string::npos);
}

ECF_TEST_SUITE_END()

ECF_TEST_SUITE_END()
