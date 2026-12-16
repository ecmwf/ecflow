// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VLimiterAttr.hpp"

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/node/InLimit.hpp"

//================================
// VLimiterAttrType
//================================

VLimiterAttrType::VLimiterAttrType()
    : VAttributeType("limiter") {
    dataCount_                       = 6;
    searchKeyToData_["limiter_name"] = NameIndex;
    searchKeyToData_["limiter_path"] = PathIndex;
    searchKeyToData_["name"]         = NameIndex;
    scanProc_                        = VLimiterAttr::scan;
}

QString VLimiterAttrType::toolTip(QStringList d) const {
    QString t = "<b>Type:</b> Limiter<br>";
    if (d.count() == dataCount_) {
        t += "<b>Limit:</b> " + d[NameIndex] + "<br>";
        t += "<b>Node:</b> " + d[PathIndex] + "<br>";
        t += "<b>Tokens:</b> " + d[TokenIndex];

        if (d[SubmissionIndex] == "1") {
            t += "<br><b>Submission</b> is limited (<b>-s</b>)";
        }
        if (d[FamiliesIndex] == "1") {
            t += "<br><b>Familiy</b> is limited (<b>-n</b>)";
        }
    }
    return t;
}

QString VLimiterAttrType::definition(QStringList d) const {
    QString t = "inlimit";
    if (d.count() == dataCount_) {
        if (d[SubmissionIndex] == "1") {
            t += " -s";
        }
        if (d[FamiliesIndex] == "1") {
            t += " -n";
        }

        t += " " + d[PathIndex] + ":" + d[NameIndex] + " " + d[TokenIndex];
    }
    return t;
}

void VLimiterAttrType::encode(const InLimit& lim, QStringList& data) const {
    data << qName_ << QString::fromStdString(lim.name()) << QString::fromStdString(lim.pathToNode())
         << QString::number(lim.tokens()) << QString((lim.limit_submission()) ? "1" : "0")
         << QString((lim.limit_this_node_only()) ? "1" : "0");
}

//=====================================================
//
// VLimiterAttr
//
//=====================================================

VLimiterAttr::VLimiterAttr(VNode* parent, const InLimit& /*lim*/, int index)
    : VAttribute(parent, index) {
}

VAttributeType* VLimiterAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("limiter");
    return atype;
}

QStringList VLimiterAttr::data(bool /*firstLine*/) const {
    static auto* atype = static_cast<VLimiterAttrType*>(type());
    QStringList s;
    if (parent_->node_) {
        const std::vector<InLimit>& v = parent_->node_->inlimits();
        // The inlimit may have been deleted already, before the node is scanned again
        if (index_ >= 0 && index_ < static_cast<int>(v.size())) {
            atype->encode(v.at(index_), s);
        }
    }
    return s;
}

bool VLimiterAttr::sameAs(QStringList d) const {
    // Inlimits of the same name may refer to limits of different nodes: the path tells them apart
    const int path = type()->searchKeyToDataIndex("limiter_path");
    if (!VAttribute::sameAs(d) || path == -1 || path >= d.count()) {
        return false;
    }
    const QStringList own = data(true);
    return path < own.count() && d.at(path) == own.at(path);
}

std::string VLimiterAttr::strName() const {
    if (parent_->node_) {
        const std::vector<InLimit>& v = parent_->node_->inlimits();
        // The inlimit may have been deleted already, before the node is scanned again
        if (index_ >= 0 && index_ < static_cast<int>(v.size())) {
            return v.at(index_).name();
        }
    }
    return {};
}

void VLimiterAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (vnode->node_) {
        const std::vector<InLimit>& v = vnode->node_->inlimits();
        auto n                        = static_cast<int>(v.size());
        for (int i = 0; i < n; i++) {
            vec.push_back(new VLimiterAttr(vnode, v[i], i));
        }
    }
}
