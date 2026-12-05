// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <atomic>
#include <string>
#include <utility>
#include <vector>

#include "StringMatchMode.hpp"
#include "VAttribute.hpp"
#include "VInfo.hpp"
#include "VItem.hpp"
#include "VNState.hpp"
#include "VSState.hpp"
#include "ecflow/core/DState.hpp"

class VItem;
class VAttributeType;

// ----------------------
// Node condition classes
// ----------------------

class BaseNodeCondition; // forward declaration

class NodeExpressionParser {
public:
    enum NodeType { SERVER, SUITE, FAMILY, TASK, ALIAS, NODE, BAD };

    enum AttributeType {
        ATTRIBUTE,
        METER,
        EVENT,
        REPEAT,
        TRIGGER,
        LABEL,
        TIME,
        DATE,
        LATE,
        LIMIT,
        LIMITER,
        VAR,
        GENVAR,
        AVISO,
        MIRROR,
        PERMISSIONS,
        BADATTRIBUTE
    };

    static NodeExpressionParser* instance();

    BaseNodeCondition* parseWholeExpression(const std::string&, bool caseSensitiveStringMatch = true);

    NodeType nodeType(const std::string& name) const;
    const std::string& typeName(const NodeType&) const;
    VAttributeType* toAttrType(const std::string& name) const;
    // AttributeType toAttrType(const std::string &name) const;
    // const std::string& toAttrName(const AttributeType&) const;

protected:
    NodeExpressionParser();

    bool isMenuMode(const std::string& str) const;
    bool isEnvVar(const std::string& str) const;
    bool isNodeHasAttribute(const std::string& str) const;
    bool isNodeFlag(const std::string& str) const;
    bool isWhatToSearchIn(const std::string& str, bool& isAttribute) const;
#if 0
    bool isAttribute(const std::string &str) const;
#endif
    bool isAttributeState(const std::string& str) const;
    bool isIsoDate(const std::string& str) const;

    BaseNodeCondition* parseExpression(bool caseSensitiveStringMatch);
    void setTokens(std::vector<std::string>& tokens) {
        tokens_ = tokens;
        i_      = tokens_.begin();
    }
    std::vector<BaseNodeCondition*> popLastNOperands(std::vector<BaseNodeCondition*>& inOperands, int n);

    static NodeExpressionParser* instance_;
    std::vector<std::string> tokens_;
    std::vector<std::string>::const_iterator i_;
    std::map<std::string, NodeType> nameToNodeType_;
    std::map<NodeType, std::string> nodeTypeToName_;

    std::map<std::string, VAttributeType*> nameToAttrType_;

    // std::map<std::string,AttributeType> nameToAttrType_;
    // std::map<AttributeType,std::string> attrTypeToName_;
    std::string badTypeStr_;
    std::string badAttributeStr_;
};

// -----------------------------------------------------------------
// BaseNodeCondition
// The parent class for all node conditions.
// delayUnwinding: choose whether to unwind the function stack
// immediately after parsing this condition, or delay until we've
// reached the end of the current sub-expression. Set to true for
// loosely-coupled operators such as 'and', and set to false for
// others which need to consume their arguments immediately.
// -----------------------------------------------------------------

class BaseNodeCondition {
public:
    BaseNodeCondition() {
        delayUnwinding_ = false;
        ++alive_;
    }
    BaseNodeCondition(const BaseNodeCondition&)            = delete;
    BaseNodeCondition& operator=(const BaseNodeCondition&) = delete;
    ///
    /// @brief Destroys the condition, and the operands it owns.
    ///
    virtual ~BaseNodeCondition();

    ///
    /// @brief Returns the number of conditions alive, to verify that a parsed expression releases all of them.
    ///
    /// @return The number of conditions constructed and not yet destroyed.
    ///
    static long alive() { return alive_; }

    bool execute(VInfo_ptr nodeInfo);
    virtual bool execute(VItem* item) = 0;

    virtual int numOperands() { return 0; }
    virtual std::string print() = 0;
    virtual bool operand2IsArbitraryString() { return false; }

    ///
    /// @brief Sets the operands of the condition, which takes their ownership and releases those it held.
    ///
    /// @param[in] ops The operands, allocated with new.
    ///
    void setOperands(std::vector<BaseNodeCondition*> ops);
    bool containsAttributeSearch();
    bool delayUnwinding() const { return delayUnwinding_; }

protected:
    virtual bool searchInAttributes() { return false; }

    std::vector<BaseNodeCondition*> operands_;
    bool delayUnwinding_;

private:
    static std::atomic<long> alive_;
};

// -----------------------------------------------------------------

class AndNodeCondition : public BaseNodeCondition {
public:
    AndNodeCondition() { delayUnwinding_ = true; }
    ~AndNodeCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override {
        return std::string("and") + "(" + operands_[0]->print() + "," + operands_[1]->print() + ")";
    }
};

// -----------------------------------------------------------------

class OrNodeCondition : public BaseNodeCondition {
public:
    OrNodeCondition() { delayUnwinding_ = true; }
    ~OrNodeCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override {
        return std::string("or") + "(" + operands_[0]->print() + "," + operands_[1]->print() + ")";
    }
};

// -----------------------------------------------------------------

class NotNodeCondition : public BaseNodeCondition {
public:
    NotNodeCondition()           = default;
    ~NotNodeCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 1; }
    std::string print() override { return std::string("not") + "(" + operands_[0]->print() + ")"; }
};

// --------------------------------
// String matching utitlity classes
// --------------------------------

// note that it would be ideal for the match() function to take references to strings
// for efficiency, but this is not always possible.

class StringMatchBase {
public:
    explicit StringMatchBase(bool caseSensitive) { caseSensitive_ = caseSensitive; }
    virtual ~StringMatchBase() = default;

    virtual bool match(std::string searchFor, std::string searchIn) = 0;

protected:
    bool caseSensitive_;
};

class StringMatchExact : public StringMatchBase {
public:
    explicit StringMatchExact(bool caseSensitive)
        : StringMatchBase(caseSensitive) {}
    ~StringMatchExact() override = default;

    bool match(std::string searchFor, std::string searchIn) override;
};

class StringMatchContains : public StringMatchBase {
public:
    explicit StringMatchContains(bool caseSensitive)
        : StringMatchBase(caseSensitive) {}
    ~StringMatchContains() override = default;

    bool match(std::string searchFor, std::string searchIn) override;
};

class StringMatchWildcard : public StringMatchBase {
public:
    explicit StringMatchWildcard(bool caseSensitive)
        : StringMatchBase(caseSensitive) {}
    ~StringMatchWildcard() override = default;

    bool match(std::string searchFor, std::string searchIn) override;
};

class StringMatchRegexp : public StringMatchBase {
public:
    explicit StringMatchRegexp(bool caseSensitive)
        : StringMatchBase(caseSensitive) {}
    ~StringMatchRegexp() override = default;

    bool match(std::string searchFor, std::string searchIn) override;
};

// -----------------------------------------------------------------

// -------------------------
// String matching condition
// -------------------------

class StringMatchCondition : public BaseNodeCondition {
public:
    StringMatchCondition(StringMatchMode::Mode matchMode, bool caseSensitive);
    ~StringMatchCondition() override {
        if (matcher_) {
            delete matcher_;
        }
    }
    StringMatchCondition(const StringMatchCondition&)            = delete;
    StringMatchCondition& operator=(const StringMatchCondition&) = delete;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override { return operands_[0]->print() + " = " + operands_[1]->print(); }
    bool operand2IsArbitraryString() override { return true; }

private:
    StringMatchBase* matcher_{nullptr};
};

// -----------------------------------------------------------------

// ---------------------------
// Basic true/false conditions
// ---------------------------

class TrueNodeCondition : public BaseNodeCondition {
public:
    TrueNodeCondition()           = default;
    ~TrueNodeCondition() override = default;

    bool execute(VItem*) override { return true; }
    std::string print() override { return std::string("true"); }
};

class FalseNodeCondition : public BaseNodeCondition {
public:
    FalseNodeCondition()           = default;
    ~FalseNodeCondition() override = default;

    bool execute(VItem*) override { return false; }
    std::string print() override { return std::string("false"); }
};

// -----------------------------------------------------------------

// -------------------
// Node type condition
// -------------------

class TypeNodeCondition : public BaseNodeCondition {
public:
    explicit TypeNodeCondition(NodeExpressionParser::NodeType type) { type_ = type; }
    ~TypeNodeCondition() override = default;

    bool execute(VItem* node) override;
    std::string print() override { return NodeExpressionParser::instance()->typeName(type_); }

private:
    NodeExpressionParser::NodeType type_;
};

// -----------------------------------------------------------------

// --------------------
// Node state condition
// --------------------

class StateNodeCondition : public BaseNodeCondition {
public:
    explicit StateNodeCondition(QString stateName)
        : stateName_(stateName) {}
    ~StateNodeCondition() override = default;

    bool execute(VItem* node) override;
    std::string print() override { return stateName_.toStdString(); }

private:
    QString stateName_;
};

// -----------------------------------------------------------------

// --------------------
// User level condition
// --------------------

class NodeMenuModeCondition : public BaseNodeCondition {
public:
    explicit NodeMenuModeCondition(QString menuModeName)
        : menuModeName_(menuModeName) {}
    ~NodeMenuModeCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return menuModeName_.toStdString(); }

private:
    QString menuModeName_;
};

// -----------------------------------------------------------------

// --------------------
// Envvar condition
// --------------------

class EnvVarCondition : public BaseNodeCondition {
public:
    explicit EnvVarCondition(QString envVarName)
        : envVarName_(envVarName),
          defined_(-1) {}
    ~EnvVarCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return envVarName_.toStdString(); }

private:
    QString envVarName_;
    int defined_;
};

// -----------------------------------------------------------------

// --------------------
// UI state condition
// --------------------

class UIStateCondition : public BaseNodeCondition {
public:
    explicit UIStateCondition(const std::string& uiStateName)
        : uiStateName_(uiStateName) {}
    ~UIStateCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return uiStateName_; }

private:
    std::string uiStateName_;
};

// -----------------------------------------------------------------

// ------------------------
// Node attribute condition
// ------------------------

class NodeAttributeCondition : public BaseNodeCondition {
public:
    explicit NodeAttributeCondition(QString nodeAttrName)
        : nodeAttrName_(nodeAttrName) {}
    ~NodeAttributeCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return nodeAttrName_.toStdString(); }

private:
    QString nodeAttrName_;
};

// -----------------------------------------------------------------

// ------------------------
// Node flag condition
// ------------------------

class NodeFlagCondition : public BaseNodeCondition {
public:
    explicit NodeFlagCondition(QString nodeFlagName)
        : nodeFlagName_(nodeFlagName) {}
    ~NodeFlagCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return nodeFlagName_.toStdString(); }

private:
    QString nodeFlagName_;
};
// -----------------------------------------------------------------

// ----------------------------------
// ISO date condition
// ----------------------------------

class IsoDateCondition : public BaseNodeCondition {
public:
    explicit IsoDateCondition(QString str = QString());
    ~IsoDateCondition() override = default;

    bool execute(VItem*) override { return false; }
    std::string print() override;
    virtual qint64 secsSinceEpoch(VItem*) const { return secsSinceEpoch_; }

private:
    qint64 secsSinceEpoch_{-1};
};

// ----------------------------------
// Node status change date condition
// ----------------------------------

class NodeStatusChangeDateCondition : public IsoDateCondition {
public:
    explicit NodeStatusChangeDateCondition()  = default;
    ~NodeStatusChangeDateCondition() override = default;

    bool execute(VItem*) override { return false; }
    std::string print() override;
    qint64 secsSinceEpoch(VItem*) const override;
};

// --------------------------------
// ISO date comparison conditions
// --------------------------------

class IsoDateGreaterThanEqualCondition : public BaseNodeCondition {
public:
    IsoDateGreaterThanEqualCondition()           = default;
    ~IsoDateGreaterThanEqualCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override;
};

class IsoDateGreaterThanCondition : public BaseNodeCondition {
public:
    IsoDateGreaterThanCondition()           = default;
    ~IsoDateGreaterThanCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override;
};

class IsoDateLessThanEqualCondition : public BaseNodeCondition {
public:
    IsoDateLessThanEqualCondition()           = default;
    ~IsoDateLessThanEqualCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override;
};

class IsoDateLessThanCondition : public BaseNodeCondition {
public:
    IsoDateLessThanCondition()           = default;
    ~IsoDateLessThanCondition() override = default;

    bool execute(VItem* node) override;
    int numOperands() override { return 2; }
    std::string print() override;
};

// -----------------------------------------------------------------

// -----------------
// Search conditions
// -----------------

class WhatToSearchInOperand : public BaseNodeCondition {
public:
    explicit WhatToSearchInOperand(std::string what, bool& attr);
    ~WhatToSearchInOperand() override;

    const std::string& name() const { return what_; }
    bool execute(VItem* /*node*/) override { return false; } // not called
    std::string print() override { return what_; }
    const std::string& what() const { return what_; }

private:
    std::string what_; // TODO XXX: optimise - we should store an enum here
    bool searchInAttributes_;

    bool searchInAttributes() override { return searchInAttributes_; }
};

// -----------------------------------------------------------------

class WhatToSearchForOperand : public BaseNodeCondition {
public:
    explicit WhatToSearchForOperand(const std::string& what)
        : what_(what) {}
    ~WhatToSearchForOperand() override;

    std::string name() { return what_; }
    bool execute(VItem* /*node*/) override { return false; } // not called
    std::string print() override { return what_; }
    std::string what() { return what_; }

private:
    std::string what_;
};

// ------------------------
// Attribute condition
// ------------------------

class AttributeCondition : public BaseNodeCondition {
public:
    // explicit AttributeCondition(NodeExpressionParser::AttributeType type) {type_ = type;}
    explicit AttributeCondition(VAttributeType* type)
        : type_(type) {}
    ~AttributeCondition() override = default;

    bool execute(VItem*) override;
    // std::string print() {return NodeExpressionParser::instance()->toAttrName(type_);}
    std::string print() override { return ""; /*type_->strName();*/ }

private:
    // NodeExpressionParser::AttributeType type_;
    VAttributeType* type_;
};

//---------------------------------
// Node attribute state condition
// ----------------------------

class AttributeStateCondition : public BaseNodeCondition {
public:
    explicit AttributeStateCondition(QString attrState)
        : attrState_(attrState) {}
    ~AttributeStateCondition() override = default;

    bool execute(VItem*) override;
    std::string print() override { return attrState_.toStdString(); }

private:
    QString attrState_;
};
