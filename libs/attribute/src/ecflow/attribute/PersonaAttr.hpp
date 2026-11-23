// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>

namespace cereal {
class access;
}

namespace ecf {

///
/// @brief Represents the Persona of a node: the name of the OS account that runs the commands of the node.
///
/// @details The value is a portable user name: 1 to 32 characters among the ASCII letters, the digits, '.', '_'
///          and '-', not starting with '-', and not made of digits only (numeric identifiers are not accepted). The
///          value is only checked syntactically; whether it names an existing account is decided elsewhere, by the
///          server, when a command is spawned.
///
/// @invariant A non-default instance always holds a valid user name.
///
class PersonaAttr {
public:
    ///
    /// @brief Creates an empty Persona, only meant to be assigned or restored from a serialised form.
    ///
    /// @details Restoring a serialised form validates it like create(), and throws std::runtime_error when it is
    ///          not a valid Persona; an empty Persona can therefore not be restored.
    ///
    PersonaAttr() = default;

    ///
    /// @brief Creates a Persona from a user name.
    ///
    /// @param[in] user The user name.
    /// @return The Persona naming @p user.
    /// @throws std::runtime_error if @p user is not a portable user name; the message names the value.
    ///
    static PersonaAttr create(const std::string& user);

    ///
    /// @brief Checks whether a text is a portable user name, and so a valid Persona.
    ///
    /// @param[in] user The candidate user name.
    /// @return true if @p user is a portable user name; false otherwise. Never throws.
    ///
    static bool is_valid(const std::string& user) noexcept;

    ///
    /// @brief Returns the user name.
    ///
    /// @return The user name; empty only for a default-constructed instance.
    ///
    [[nodiscard]] const std::string& user() const { return user_; }

    ///
    /// @brief Returns the definition-format form of the attribute.
    ///
    /// @return The attribute as `persona <user>`.
    ///
    [[nodiscard]] std::string toString() const;

    ///
    /// @brief Appends the definition-format form of the attribute to a string.
    ///
    /// @param[in,out] ret The string to which `persona <user>` is appended.
    ///
    void write(std::string& ret) const;

    ///
    /// @brief Compares two Personas.
    ///
    /// @param[in] rhs The Persona to compare with.
    /// @return true if both name the same user, compared case-sensitively; false otherwise.
    ///
    bool operator==(const PersonaAttr& rhs) const;

private:
    explicit PersonaAttr(std::string user);

    std::string user_;

    friend class cereal::access;
    template <class Archive>
    void serialize(Archive& ar);
};

} // namespace ecf
