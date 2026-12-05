// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VAutoRestoreAttr.hpp"

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/attribute/NodeAttr.hpp"

//================================
// VAutoRestoreAttrType
//================================

VAutoRestoreAttrType::VAutoRestoreAttrType()
    : VAttributeType("autorestore") {
    dataCount_                            = 2;
    searchKeyToData_["autorestore_value"] = ValueIndex;
    searchKeyToData_["name"]              = TypeIndex;
    scanProc_                             = VAutoRestoreAttr::scan;
}

QString VAutoRestoreAttrType::toolTip(QStringList d) const {
    QString t = "<b>Type:</b> Autorestore<br>";

    if (d.count() == dataCount_) {
        t += "<b>Value:</b> " + d[ValueIndex];
    }
    return t;
}

QString VAutoRestoreAttrType::definition(QStringList d) const {
    QString t = "autorestore";
    if (d.count() == dataCount_) {
        t += " " + d[ValueIndex];
    }
    return t;
}

void VAutoRestoreAttrType::encode(ecf::AutoRestoreAttr* a, QStringList& data) const {
    if (a) {
        data << qName_;
        QString aStr("autorestore ");
        std::string v = a->toString();
        QString s     = QString::fromStdString(v);
        if (s.startsWith(aStr)) {
            data << s.mid(aStr.size());
        }
    }
}

//=====================================================
//
// VAutoRestoreAttr
//
//=====================================================

VAutoRestoreAttr::VAutoRestoreAttr(VNode* parent)
    : VAttribute(parent, 0) {
}

std::string VAutoRestoreAttr::strName() const {
    // The attribute can be gone, before the attributes of the node are scanned again: no name
    if (node_ptr node = parent_->node(); node && node->get_autorestore()) {
        return {"autorestore"};
    }
    return {};
}

VAttributeType* VAutoRestoreAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("autorestore");
    return atype;
}

QStringList VAutoRestoreAttr::data(bool /*firstLine*/) const {
    static auto* atype = static_cast<VAutoRestoreAttrType*>(type());
    QStringList s;
    if (node_ptr node = parent_->node()) {
        ecf::AutoRestoreAttr* a = node->get_autorestore();
        atype->encode(a, s);
    }
    return s;
}

void VAutoRestoreAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (node_ptr node = vnode->node()) {
        if (ecf::AutoRestoreAttr* found = node->get_autorestore(); found) {
            vec.push_back(new VAutoRestoreAttr(vnode));
        }
    }
}
