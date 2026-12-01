// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>

#include <QString>
#include <QStringList>

#include "VAttribute.hpp"
#include "VAttributeType.hpp"

namespace ecf {
class PersonaAttr;
}
class Node;
class VNode;

///
/// @brief The attribute type of the Persona, the account under which a server enabling Personas runs the job, kill and
///        status commands of a node.
///
/// @details Its data are the name of the type and the user of the Persona; the search knows the user as
///          `persona_value`.
///
class VPersonaAttrType : public VAttributeType {
public:
    ///
    /// @brief Registers the type `persona`, with its search keys: `persona_value`, the user, and `name`, the type name,
    ///        by which an attribute found by the search is recovered (a node holds at most one Persona).
    ///
    explicit VPersonaAttrType();

    ///
    /// @brief Returns the tooltip of a Persona attribute.
    ///
    /// @param[in] d The data of the attribute.
    /// @return "<b>Type:</b> Persona<br><b>Value:</b> <user>", without the value for data of another shape.
    ///
    QString toolTip(QStringList d) const override;

    ///
    /// @brief Returns the definition of a Persona attribute, as in a definition file.
    ///
    /// @param[in] d The data of the attribute.
    /// @return "persona <user>", without the user for data of another shape.
    ///
    QString definition(QStringList d) const override;

    ///
    /// @brief Encodes a Persona as the data of its attribute.
    ///
    /// @param[in] persona The Persona, or nullptr.
    /// @param[out] data The data, to which nothing is added for a nullptr Persona.
    ///
    void encode(const ecf::PersonaAttr* persona, QStringList& data) const;

private:
    enum DataIndex { TypeIndex = 0, ValueIndex = 1 };
};

///
/// @brief The Persona held by a node itself, shown as an attribute of the node; an inherited Persona is not.
///
class VPersonaAttr : public VAttribute {
public:
    ///
    /// @brief Creates the Persona attribute of a node.
    ///
    /// @param[in] parent The node, which holds a Persona and owns the attribute.
    ///
    explicit VPersonaAttr(VNode* parent);

    ///
    /// @brief Returns the type of the attribute.
    ///
    /// @return The type `persona`.
    ///
    VAttributeType* type() const override;

    ///
    /// @brief Returns the data of the attribute: the type name and the user of the Persona of its node.
    ///
    /// @param[in] firstLine Ignored: the data hold one line.
    /// @return The data, empty when the node no longer holds a Persona.
    ///
    QStringList data(bool firstLine) const override;

    ///
    /// @brief Returns the name of the attribute: its type name, as a node holds at most one Persona.
    ///
    /// @return "persona".
    ///
    std::string strName() const override;

    ///
    /// @brief Adds the attribute of the Persona held by a node, if any.
    ///
    /// @param[in] vnode The node.
    /// @param[in,out] vec The attributes of the node.
    ///
    static void scan(VNode* vnode, std::vector<VAttribute*>& vec);

    ///
    /// @brief Returns the command changing the Persona of the node of a menu or an editor.
    ///
    /// @param[in] operation `create`, `update` or `remove`.
    /// @param[in] user The Persona, for `create` and `update`; ignored for `remove`.
    /// @return The command, with the placeholder of the path of the node, as the command handler runs it.
    ///
    static std::vector<std::string> command(const std::string& operation, const std::string& user);

    ///
    /// @brief Returns the command creating the Persona of a node, from the answer to the dialog asking for it.
    ///
    /// @details The node is the one selected when the dialog opened, as it is once the dialog closes: a
    ///          synchronisation while the dialog was open may have removed it.
    ///
    /// @param[in] target The node, or nullptr when it is no longer available.
    /// @param[in] accepted Whether the dialog was accepted.
    /// @param[in] answer The name typed, compared once trimmed.
    /// @param[out] error The reason for which nothing is to be run, for the user (for an invalid name, the rule of the
    ///                   name, as every interface reports it); empty when cancelled.
    /// @return The command, or an empty one when nothing is to be run.
    ///
    static std::vector<std::string>
    creation(const VNode* target, bool accepted, const QString& answer, std::string& error);

    ///
    /// @brief Returns the line of the information panel giving the effective Persona of a node and its origin.
    ///
    /// @param[in] node The node; for an alias, the Persona of its task applies.
    /// @return "persona : <user> (from <path>)", or "persona : <n/a>" without a Persona on the path, and a newline.
    ///
    static std::string effective_persona(const Node& node);

    ///
    /// @brief Tells whether a change of the Persona of a node can change the effective Persona of another.
    ///
    /// @details The definitions are those after the change, as when it is notified. The change affects the node shown
    ///          unless its effective Persona comes from a node closer to it than the one changed: its own Persona, or
    ///          that of an ancestor below the one changed.
    ///
    /// @param[in] shown The node whose effective Persona is shown.
    /// @param[in] changed The node whose Persona was created, changed or removed: the node shown or an ancestor.
    /// @return true when the effective Persona shown can have changed.
    ///
    static bool affects_effective_persona(const Node& shown, const Node& changed);
};
