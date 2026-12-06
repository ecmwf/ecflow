// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>

#include <QStringList>

#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"

class AttributeFilter;
class VAttributeType;
class VNode;

class VAutoRestoreAttrType : public VAttributeType {
public:
    explicit VAutoRestoreAttrType();
    QString toolTip(QStringList d) const override;
    QString definition(QStringList d) const override;
    void encode(ecf::AutoRestoreAttr*, QStringList&) const;

private:
    enum DataIndex { TypeIndex = 0, ValueIndex = 1 };
};

class VAutoRestoreAttr : public VAttribute {

public:
    explicit VAutoRestoreAttr(VNode* parent);

    VAttributeType* type() const override;
    QStringList data(bool firstLine) const override;

    ///
    /// @brief Returns the name of the attribute: its type name, as a node holds at most one autorestore attribute.
    ///
    /// @return "autorestore"; empty when the attribute is gone, before the node is scanned again.
    ///
    std::string strName() const override;

    static void scan(VNode* vnode, std::vector<VAttribute*>& vec);
};
