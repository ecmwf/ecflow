// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

///
/// \brief Parser for whitelist file
///

#include <string>
#include <unordered_map>
#include <vector>

// ----------------------------------------------------------------
// The whiteList file, is used to indicate users who are allowed
// read/write access to the server when calling *user* commands

class WhiteListFile {
public:
    WhiteListFile();

    // Disable copy (and move) semantics
    WhiteListFile(const WhiteListFile&)                  = delete;
    const WhiteListFile& operator=(const WhiteListFile&) = delete;
    WhiteListFile(WhiteListFile&&)                       = delete;
    WhiteListFile& operator=(WhiteListFile&&)            = delete;

    ~WhiteListFile();

    // If any user in read/write lists, then it has read access.
    // However, when paths are specified the returns may not be the same. i.e,
    //    verify_read_access("userX") != verify_read_access("userX","/f")
    // This is because different commands, call different functions:
    // Hence if we have:
    //              verify_read_access(userX) verify_read_access(userX,'/f') verify_read_access(userX,'/s1')
    //  userX  /s1               TRUE                  FALSE                        TRUE
    //  -userX /s2               TRUE                  FALSE                        FALSE
    //
    // If we also add * in the mix: All users have read/write access to suite `/a`, and read access to `/b`
    //  *  /a
    //  -* /b
    //  userX  /s1
    //  -userX /s2
    // HENCE:
    //    verify_read_access(userX)   -> TRUE
    //    verify_read_access(yy)      -> TRUE  // yy qualifies as all users
    //   verify_read_access(userX,/a) -> TRUE
    //   verify_read_access(yy,/a)    -> TRUE
    bool verify_read_access(const std::string& user) const;
    bool verify_read_access(const std::string& user, const std::string& path) const;
    bool verify_read_access(const std::string& user, const std::vector<std::string>& paths) const;

    bool verify_write_access(const std::string& user) const;
    bool verify_write_access(const std::string& user, const std::string& path) const;
    bool verify_write_access(const std::string& user, const std::vector<std::string>& paths) const;

    ///
    /// @brief Describes the access granted by the loaded whitelist, one rule per user.
    ///
    /// Each rule is `<user> = <access>`, where the access is `read/write` or `read`, each optionally followed by the
    /// paths it is limited to, e.g. `alice = read/write /a,/b; read /c`. The user `*` stands for all users. The rules
    /// are ordered by user; the write access granted to the server user is marked `(server user)`.
    ///
    /// @return The rules; a whitelist without users is described as `* = read/write (no users specified)`.
    ///
    [[nodiscard]] std::vector<std::string> access_rules() const;

    ///
    /// @brief Describes the access granted by the loaded whitelist, as text.
    ///
    /// @return The rules given by access_rules(), one per line.
    ///
    [[nodiscard]] std::string dump_valid_users() const;

    ///
    /// @brief Returns the path of the loaded whitelist file.
    ///
    /// @return The path, as given to load(); empty before loading.
    ///
    [[nodiscard]] const std::string& path() const { return white_list_file_; }

    // Parse the file if any errors found return false and errorMsg
    // The parser expects version number  4.4.5
    bool load(const std::string& file, std::string& errorMsg);

    ///
    /// @brief Exchanges loaded access rules, wildcard flags and source paths without parsing or allocating.
    ///
    /// @param[in,out] other Whitelist receiving the previous access rules and path
    ///
    void swap(WhiteListFile& other) noexcept;

    // Function used in test:
    // Will overwrite the existing file
    static bool createWithReadAccess(const std::string& pathToFile, std::string& errorMsg);
    static bool createWithWriteAccess(const std::string& pathToFile, std::string& errorMsg);
    static bool createWithNoAccess(const std::string& pathToFile, std::string& errorMsg);
    static bool createEmpty(const std::string& pathToFile, std::string& errorMsg);

    size_t read_access_size() const { return users_with_read_access_.size(); }
    size_t write_access_size() const { return users_with_write_access_.size(); }

    ///
    /// @brief Adds an entry giving the account running the server read and write access to the server and to every
    ///        node, unless the white list gives the account write access to the server already, or names it with write
    ///        access to some paths.
    ///
    /// The server calls it after each load, so that the account can reload the white list. The entry overrides a
    /// read-only entry for the account; the other entries are left unchanged. An account named with write access to
    /// some paths gets no entry, and cannot reload the white list.
    ///
    void allow_write_access_for_server_user();

private:
    bool validateVersionNumber(const std::string& line, std::string& errorMsg) const;
    bool add_user(std::vector<std::string>& tokens, std::string& error_msg);

    using mymap = std::unordered_map<std::string, std::vector<std::string>>;
    bool verify_path_access(const std::string& user, const std::vector<std::string>& paths, const mymap&) const;
    bool verify_path_access(const std::string& user, const std::string& path, const mymap&) const;

    bool all_users_have_read_access_{false};
    bool all_users_have_write_access_{false};
    std::string white_list_file_;
    std::string server_user_; ///< The server user, when granted write access by allow_write_access_for_server_user()
    mymap users_with_read_access_;  // user,paths
    mymap users_with_write_access_; // user,paths
};
