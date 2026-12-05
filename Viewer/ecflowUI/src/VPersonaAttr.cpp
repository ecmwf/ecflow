// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VPersonaAttr.hpp"

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/base/cts/user/PersonaCmd.hpp"
#include "ecflow/node/Persona.hpp"

//
// VPersonaAttrType
//

VPersonaAttrType::VPersonaAttrType()
    : VAttributeType("persona") {
    dataCount_                        = 2;
    searchKeyToData_["persona_value"] = ValueIndex;
    searchKeyToData_["name"]          = TypeIndex;
    scanProc_                         = VPersonaAttr::scan;
}

QString VPersonaAttrType::toolTip(QStringList d) const {
    QString t = "<b>Type:</b> Persona<br>";
    if (d.count() == dataCount_) {
        t += "<b>Value:</b> " + d.at(ValueIndex);
    }
    return t;
}

QString VPersonaAttrType::definition(QStringList d) const {
    QString t = "persona";
    if (d.count() == dataCount_) {
        t += " " + d.at(ValueIndex);
    }
    return t;
}

void VPersonaAttrType::encode(const ecf::PersonaAttr* persona, QStringList& data) const {
    if (persona) {
        data << qName_ << QString::fromStdString(persona->user());
    }
}

//
// VPersonaAttr
//

VPersonaAttr::VPersonaAttr(VNode* parent)
    : VAttribute(parent, 0) {
}

VAttributeType* VPersonaAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("persona");
    return atype;
}

QStringList VPersonaAttr::data(bool /*firstLine*/) const {
    static auto* atype = static_cast<VPersonaAttrType*>(type());
    QStringList s;
    if (node_ptr node = parent_->node()) {
        atype->encode(node->get_persona(), s);
    }
    return s;
}

std::string VPersonaAttr::strName() const {
    // The attribute can be gone, before the attributes of the node are scanned again: no name
    if (node_ptr node = parent_->node(); node && node->get_persona()) {
        return {"persona"};
    }
    return {};
}

void VPersonaAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (node_ptr node = vnode->node()) {
        if (node->get_persona()) {
            vec.push_back(new VPersonaAttr(vnode));
        }
    }
}

std::vector<std::string> VPersonaAttr::command(const std::string& operation, const std::string& user) {
    std::vector<std::string> cmd{"ecflow_client", "--persona=" + operation, "<full_name>"};
    if (operation != "remove") {
        cmd.push_back(user);
    }
    return cmd;
}

std::vector<std::string>
VPersonaAttr::creation(const VNode* target, bool accepted, const QString& answer, std::string& error) {
    error.clear();
    if (!accepted) {
        return {};
    }
    if (!target || !target->node()) {
        error = "The node is no longer available: its Persona was not created";
        return {};
    }
    const std::string user = answer.trimmed().toStdString();
    try {
        (void)ecf::PersonaAttr::create(user); // its message gives the rule, as every interface reports it
    }
    catch (const std::exception& e) {
        error = e.what();
        return {};
    }
    return command("create", user);
}

std::string VPersonaAttr::effective_persona(const Node& node) {
    if (auto resolved = ecf::persona::resolve(node); resolved) {
        return resolved->persona.user() + " (from " + resolved->origin_path() + ")";
    }
    return std::string(PersonaCmd::absent);
}

bool VPersonaAttr::affects_effective_persona(const Node& shown, const Node& changed) {
    auto resolved = ecf::persona::resolve(shown);
    if (!resolved || resolved->origin == &changed) {
        return true;
    }
    // Unaffected when the origin lies strictly below the node changed, on the path of the node shown
    for (const Node* n = resolved->origin->parent(); n; n = n->parent()) {
        if (n == &changed) {
            return false;
        }
    }
    return true;
}
