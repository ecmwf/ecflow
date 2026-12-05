// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>

#include <QStringList>

#include "VItem.hpp"

class AttributeFilter;
class VAttributeType;
class VNode;
class VAttribute;

class VAttribute : public VItem {
public:
    VAttribute(VNode* parent, int index);
    ~VAttribute() override;

    virtual VAttributeType* type() const = 0;
    virtual const std::string& subType() const;
    virtual int lineNum() const { return 1; }
    ServerHandler* server() const override;
    VServer* root() const override;
    VAttribute* isAttribute() const override { return const_cast<VAttribute*>(this); }
    QString toolTip() const;
    QString name() const override;
    std::string strName() const override;
    const std::string& typeName() const override;
    std::string fullPath() const override;
    virtual QStringList data(bool firstLine = false) const = 0;
    QString definition() const;
    ///
    /// @brief Tells whether the data, as a search result keeps it, describe this attribute.
    ///
    /// @param[in] d The data: the type name, then the data of the type.
    /// @return true when the type and the name match.
    ///
    virtual bool sameAs(QStringList d) const;
    bool sameContents(VItem*) const override;
    bool value(const std::string& key, std::string& val) const;

    static void buildAlterCommand(std::vector<std::string>& cmd,
                                  const std::string& action,
                                  const std::string& type,
                                  const std::string& name,
                                  const std::string& value);

    static void buildAlterCommand(std::vector<std::string>& cmd,
                                  const std::string& action,
                                  const std::string& type,
                                  const std::string& value);

protected:
    int index_;
};
