// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VAvisoAttr.hpp"

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/node/AvisoAttr.hpp"

//================================
// VAvisoAttrType
//================================

VAvisoAttrType::VAvisoAttrType()
    : VAttributeType("aviso") {
    dataCount_                         = 10;
    searchKeyToData_["aviso_name"]     = NameIndex;
    searchKeyToData_["aviso_listener"] = ListenerIndex;
    searchKeyToData_["aviso_url"]      = UrlIndex;
    searchKeyToData_["aviso_revision"] = RevisionIndex;
    searchKeyToData_["aviso_auth"]     = AuthIndex;
    searchKeyToData_["aviso_reason"]   = ReasonIndex;
    searchKeyToData_["aviso_active"]   = ActiveIndex;
    searchKeyToData_["aviso_collapse"] = CollapseIndex;
    searchKeyToData_["aviso_repeat"]   = RepeatIndex;
    searchKeyToData_["name"]           = NameIndex;
    scanProc_                          = VAvisoAttr::scan;
}

QString VAvisoAttrType::toolTip(QStringList d) const {
    QString t = "<b>Type:</b> Aviso<br>";
    if (d.count() == dataCount_) {
        t += "<b>Name:</b> " + d[NameIndex] + "<br>";
        t += "<b>Listener:</b> " + d[ListenerIndex] + "<br>";
        t += "<b>URL:</b> " + d[UrlIndex] + "<br>";
        t += "<b>Revision:</b> " + d[RevisionIndex] + "<br>";
        t += "<b>Auth:</b> " + d[AuthIndex] + "<br>";
        t += "<b>Collapse:</b> " + d[CollapseIndex] + "<br>";
        t += "<b>Repeat:</b> " + d[RepeatIndex];
        if (auto& cfg = d[ActiveIndex]; !cfg.isEmpty()) {
            t += "<br><b>Active:</b> <span style=\"color:green\">" + cfg + "</span>";
        }
        if (auto& reason = d[ReasonIndex]; reason.size() > 2) {
            // The 'reason' is a single-quoted string, so 2 characters long means _empty_
            t += "<br><b>Reason:</b> <span style=\"color:red\">" + reason + "</span>";
        }
    }
    return t;
}

QString VAvisoAttrType::definition(QStringList d) const {
    QString t = "aviso";
    if (d.count() == dataCount_) {
        t += " " + d[NameIndex] + " '" + d[ListenerIndex] + "'";
    }
    return t;
}

void VAvisoAttrType::encode(const ecf::AvisoAttr& aviso, QStringList& data, bool firstLine) const {
    std::string val = aviso.listener();

    if (firstLine) {
        std::size_t pos = val.find("\n");
        if (pos != std::string::npos) {
            val.resize(pos);
        }
    }

    data << qName_                                   // TypeIndex
         << QString::fromStdString(aviso.name())     // NameIndex
         << QString::fromStdString(val)              // ListenerIndex
         << QString::fromStdString(aviso.url())      // UrlIndex
         << QString::number(aviso.revision())        // Revision Index
         << QString::fromStdString(aviso.auth())     // AuthIndex
         << QString::fromStdString(aviso.reason())   // ReasonIndex
         << QString::fromStdString(aviso.active())   // ActiveIndex
         << QString(aviso.collapse() ? "yes" : "no") // CollapseIndex
         << QString(aviso.repeat() ? "yes" : "no");  // RepeatIndex
}

void VAvisoAttrType::encode_empty(QStringList& data) const {
    data << qName_;
}

//=====================================================
//
// VAvisoAttr
//
//=====================================================

VAvisoAttr::VAvisoAttr(VNode* parent, [[maybe_unused]] const ecf::AvisoAttr& aviso, int index)
    : VAttribute(parent, index) {
}

int VAvisoAttr::lineNum() const {
    if (parent_->node_ && index_ >= 0 && index_ < static_cast<int>(parent_->node_->avisos().size())) {
        const std::vector<ecf::AvisoAttr>& v = parent_->node_->avisos();
        std::string val                      = v[index_].listener();
        return std::count(val.begin(), val.end(), '\n') + 1;
    }

    return 1;
}

VAttributeType* VAvisoAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("aviso");
    return atype;
}

QStringList VAvisoAttr::data(bool firstLine) const {
    static auto* atype = static_cast<VAvisoAttrType*>(type());
    QStringList s;
    if (parent_->node_) {
        const std::vector<ecf::AvisoAttr>& v = parent_->node_->avisos();
        if (index_ >= 0 && index_ < static_cast<int>(v.size())) {
            atype->encode(v[index_], s, firstLine);
        }

        // this can happen temporarily during update when:
        //
        // - an attribute was already deleted
        // - the notification was emitted from the update thread, but
        //   has not yet reached the main thread
        // - here, in the main thread, we still have the old (incorrect) attribute number
        //
        // * In this case, as safety measure, we encode an empty attribute.
        //   When the notification arrives all the attributes of the given node will be rescanned
        //   and will be set with the correct state.
        else {
            atype->encode_empty(s);
        }
    }
    return s;
}

std::string VAvisoAttr::strName() const {
    if (parent_->node_) {
        const std::vector<ecf::AvisoAttr>& v = parent_->node_->avisos();
        // The attribute may have been deleted already, before the node is scanned again (see data())
        if (index_ >= 0 && index_ < static_cast<int>(v.size())) {
            return v.at(index_).name();
        }
    }
    return {};
}

void VAvisoAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (vnode->node_) {
        const std::vector<ecf::AvisoAttr>& v = vnode->node_->avisos();

        auto n = static_cast<int>(v.size());
        for (int i = 0; i < n; i++) {
            vec.push_back(new VAvisoAttr(vnode, v[i], i));
        }
    }
}
