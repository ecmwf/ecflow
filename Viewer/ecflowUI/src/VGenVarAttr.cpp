// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VGenVarAttr.hpp"

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/attribute/NodeAttr.hpp"
#include "ecflow/core/Environment.hpp"

//================================
// VGenVarAttrType
//================================

VGenVarAttrType::VGenVarAttrType()
    : VAttributeType("genvar") {
    dataCount_                    = 3;
    searchKeyToData_["var_name"]  = NameIndex;
    searchKeyToData_["var_value"] = ValueIndex;
    searchKeyToData_["var_type"]  = TypeIndex;
    searchKeyToData_["name"]      = NameIndex;
    scanProc_                     = VGenVarAttr::scan;
}

QString VGenVarAttrType::toolTip(QStringList d) const {
    QString t = "<b>Type:</b> User variable<br>";
    if (d.count() == dataCount_) {
        t += "<b>Name:</b> " + d[NameIndex] + "<br>";
        QString s = d[ValueIndex];
        if (s.size() > 150) {
            s = s.left(150) + "...";
        }
        t += "<b>Value:</b> " + s;
    }
    return t;
}

void VGenVarAttrType::encode(const Variable& v, QStringList& data) const {
    data << qName_ << QString::fromStdString(v.name()) << QString::fromStdString(v.value());
}

//=====================================================
//
// VGenVarAttr
//
//=====================================================

VGenVarAttr::VGenVarAttr(VNode* parent, const Variable& v, int index)
    : VAttribute(parent, index),
      persona_(v.name() == ecf::environment::ECF_PERSONA) {
}

VAttributeType* VGenVarAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("genvar");
    return atype;
}

QStringList VGenVarAttr::data(bool /*firstLine*/) const {
    static auto* atype = static_cast<VGenVarAttrType*>(type());
    QStringList s;
    if (parent_) {
        if (persona_) {
            const auto name = ecf::environment::ECF_PERSONA;
            atype->encode(Variable(name, parent_->genVariable(name)), s);
            return s;
        }
        std::vector<Variable> v;
        parent_->genVariables(v);
        if (static_cast<std::size_t>(index_) < v.size()) {
            atype->encode(v[index_], s);
        }
    }
    return s;
}

std::string VGenVarAttr::strName() const {
    if (persona_) {
        return ecf::environment::ECF_PERSONA;
    }
    if (parent_) {
        std::vector<Variable> v;
        parent_->genVariables(v);
        if (static_cast<std::size_t>(index_) < v.size()) {
            return v[index_].name();
        }
    }
    return {};
}

void VGenVarAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (vnode) {
        std::vector<Variable> v;
        vnode->genVariables(v);
        auto n = static_cast<int>(v.size());
        for (int i = 0; i < n; i++) {
            vec.push_back(new VGenVarAttr(vnode, v[i], i));
        }
    }
}

bool VGenVarAttr::isReadOnly(const std::string& varName, bool generated_persona) {
    if (varName == ecf::environment::ECF_PERSONA) {
        return generated_persona;
    }
    static QStringList readOnlyVars = QStringList() << "ECF_HOST"
                                                    << "ECF_PORT"
                                                    << "ECF_PID"
                                                    << "ECF_VERSION"
                                                    << "ECF_LISTS";
    return readOnlyVars.contains(QString::fromStdString(varName));
}
