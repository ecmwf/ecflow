// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <vector>

#include <QStringList>

#include "VAttribute.hpp"
#include "VAttributeType.hpp"

class AttributeFilter;
class VAttributeType;
class VNode;

class Expression;

class VTriggerAttrType : public VAttributeType {
public:
    explicit VTriggerAttrType();
    QString toolTip(QStringList d) const override;
    QString definition(QStringList d) const override;
    void encodeTrigger(Expression*, QStringList&) const;
    void encodeComplete(Expression*, QStringList&) const;
    void encode_empty(QStringList& data) const;

private:
    enum DataIndex { TypeIndex = 0, CompleteIndex = 1, ExprIndex = 2 };
};

class VTriggerAttr : public VAttribute {

public:
    VTriggerAttr(VNode* parent, Expression*, int index);

    VAttributeType* type() const override;
    QStringList data(bool firstLine) const override;

    ///
    /// @brief Returns the name of the attribute, its type name, shared by the trigger and the complete of a node.
    ///
    /// @return "trigger"; empty when the expression is gone, before the node is scanned again.
    ///
    std::string strName() const override;

    ///
    /// @brief Tells whether the data describe this attribute, a trigger and a complete of a node being told apart.
    ///
    /// @param[in] d The data: the type name, then the data of the type.
    /// @return true when the type and the kind of expression match.
    ///
    bool sameAs(QStringList d) const override;

    ///
    /// @brief Renders the evaluation tree of the trigger (or complete) expression.
    ///
    /// The rendering is invoked from a Qt slot, which provides no exception barrier, and therefore
    /// this function does not propagate exceptions. Whenever the expression cannot be rendered, a
    /// diagnostic message is returned in place of the evaluation tree.
    ///
    /// @return The rendered evaluation tree, or a diagnostic message if the rendering failed.
    ///
    std::string ast_str() const;

    static void scan(VNode* vnode, std::vector<VAttribute*>& vec);
    static void expressions(const VNode* vnode, std::string& trigger, std::string& complete);
};
