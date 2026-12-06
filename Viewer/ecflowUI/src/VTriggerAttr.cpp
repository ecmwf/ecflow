// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VTriggerAttr.hpp"

#include <exception>

#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "ecflow/attribute/NodeAttr.hpp"
#include "ecflow/node/Expression.hpp"
#include "ecflow/node/formatter/DefsWriter.hpp"

//================================
// VTriggerAttrType
//================================

VTriggerAttrType::VTriggerAttrType()
    : VAttributeType("trigger") {
    dataCount_                             = 3;
    searchKeyToData_["trigger_type"]       = CompleteIndex;
    searchKeyToData_["trigger_expression"] = ExprIndex;
    searchKeyToData_["name"]               = TypeIndex;
    scanProc_                              = VTriggerAttr::scan;
}

QString VTriggerAttrType::toolTip(QStringList d) const {
    QString t;
    if (d.count() == dataCount_) {
        if (d[CompleteIndex] == "0") {
            t += "<b>Type:</b> Trigger<br>";
        }
        else if (d[CompleteIndex] == "1") {
            t += "<b>Type:</b> Complete<br>";
        }
        else {
            return t;
        }

        t += "<b>Expression:</b> " + d[ExprIndex];
    }
    return t;
}

QString VTriggerAttrType::definition(QStringList d) const {
    QString t;
    if (d.count() == dataCount_) {
        if (d[CompleteIndex] == "0") {
            t += "trigger";
        }
        else if (d[CompleteIndex] == "1") {
            t += "complete";
        }

        t += " " + d[ExprIndex];
    }
    return t;
}

void VTriggerAttrType::encodeTrigger(Expression* e, QStringList& data) const {
    if (e) {
        data << qName_ << "0" << QString::fromStdString(e->expression());
    }
    else {
        encode_empty(data);
    }
}

void VTriggerAttrType::encodeComplete(Expression* e, QStringList& data) const {
    if (e) {
        data << qName_ << "1" << QString::fromStdString(e->expression());
    }
    else {
        encode_empty(data);
    }
}

void VTriggerAttrType::encode_empty(QStringList& data) const {
    data << qName_ << ""
         << "";
}

//=====================================================
//
// VTriggerAttr
//
//=====================================================

VTriggerAttr::VTriggerAttr(VNode* parent, Expression*, int index)
    : VAttribute(parent, index) {
}

VAttributeType* VTriggerAttr::type() const {
    static VAttributeType* atype = VAttributeType::find("trigger");
    return atype;
}

QStringList VTriggerAttr::data(bool /*firstLine*/) const {
    static auto* atype = dynamic_cast<VTriggerAttrType*>(type());
    QStringList s;
    if (node_ptr node = parent_->node()) {
        if (index_ == 0) {
            atype->encodeTrigger(node->get_trigger(), s);
        }
        else {
            atype->encodeComplete(node->get_complete(), s);
        }
    }
    return s;
}

std::string VTriggerAttr::strName() const {
    // The expression can be gone, before the attributes of the node are scanned again: no name
    if (node_ptr node = parent_->node(); node && (index_ == 0 ? node->get_trigger() : node->get_complete())) {
        return {"trigger"};
    }
    return {};
}

bool VTriggerAttr::sameAs(QStringList d) const {
    // Both expressions of a node share the type name: the kind of expression ("0" trigger, "1" complete, as encoded
    // by VTriggerAttrType) tells them apart
    const int kind = type()->searchKeyToDataIndex("trigger_type");
    return VAttribute::sameAs(d) && kind != -1 && kind < d.count() && d.at(kind) == (index_ == 0 ? "0" : "1");
}

void VTriggerAttr::scan(VNode* vnode, std::vector<VAttribute*>& vec) {
    if (node_ptr node = vnode->node()) {
        Expression* eT = node->get_trigger();
        Expression* eC = node->get_complete();

        if (eT) {
            vec.push_back(new VTriggerAttr(vnode, eT, 0));
        }

        if (eC) {
            vec.push_back(new VTriggerAttr(vnode, eC, 1));
        }
    }
}

void VTriggerAttr::expressions(const VNode* vnode, std::string& trigger, std::string& complete) {
    if (node_ptr node = vnode->node()) {
        Expression* eT = node->get_trigger();
        Expression* eC = node->get_complete();

        if (eT) {
            trigger = eT->expression();
        }

        if (eC) {
            complete = eC->expression();
        }
    }
}

namespace detail {

template <typename STREAM>
void render_expression(Expression* e, const Node& node, STREAM& stream) {
    auto ctx = ecf::FormatContext::make_for(PrintStyle::DEFS);

    ecf::Indent l1(ctx);

    if (e->isFree()) {
        stream << l1 << "# (free)\n";
    }

    // show the Abstract Syntax Tree for the expression. This also uses Indentor
    if (auto ast = node.triggerAst(); ast != nullptr) {
        ecf::write_t(stream, *ast, ctx);
    }
}

} // namespace detail

std::string VTriggerAttr::ast_str() const {
    std::string buffer;
    try {
        ecf::stringstreambuf ss{buffer};
        if (node_ptr node = parent_->node()) {
            if (index_ == 0) {
                if (Expression* e = node->get_trigger()) {
                    detail::render_expression(e, *node, ss);
                }
            }
            else {
                if (Expression* e = node->get_complete()) {
                    detail::render_expression(e, *node, ss);
                }
            }
        }
    }
    catch (const std::exception& e) {
        // Since the rendering is invoked from a Qt slot, which provides no exception barrier of its own,
        // letting an exception reach the event loop effectively terminates the application.
        // Instead, we render a diagnostic message, and avoid the loss of the session.
        return std::string("# unable to render the expression: ") + e.what() + "\n";
    }

    return buffer;
}
