// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <memory>
#include <string>

#include <QtTest>

#include "NodeExpression.hpp"
#include "StringMatchMode.hpp"
#include "TestSuites.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "VTaskNode.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"

///
/// @brief Characterises the attributes of ecFlowUI, on an attribute type that exists already (the label): its type,
///        the data shown and the node expressions of the search.
///
class TestAttributes : public QObject {
    Q_OBJECT

private:
    ///
    /// The definitions shown: /s/f/t, with the label info 'running'; /s/f has no label
    ///
    defs_ptr defs_;
    std::unique_ptr<VServer> server_;
    // Owned here: a server deletes only the nodes it scanned itself, and a node never deletes its children
    std::unique_ptr<VNode> suite_;
    std::unique_ptr<VNode> family_;
    std::unique_ptr<VNode> task_;

    ///
    /// @brief Returns the first attribute of the given type shown for a node.
    ///
    /// @param[in] node The node.
    /// @param[in] type The name of the attribute type.
    /// @return The attribute, or nullptr when the node shows none of that type.
    ///
    static VAttribute* attribute_of(VNode* node, const std::string& type) {
        for (auto* attribute : node->attr()) {
            if (attribute->type() == VAttributeType::find(type)) {
                return attribute;
            }
        }
        return nullptr;
    }

    ///
    /// @brief Tells whether a node expression, as the search writes it, holds for an item.
    ///
    /// @param[in] expression The expression.
    /// @param[in] item The item: a node or an attribute.
    /// @return true when it holds; false otherwise, the test failing when the expression is not parsed.
    ///
    static bool holds(const std::string& expression, VItem* item) {
        std::unique_ptr<BaseNodeCondition> condition(
            NodeExpressionParser::instance()->parseWholeExpression(expression));
        if (!condition) {
            QTest::qFail(("Not parsed: " + expression).c_str(), __FILE__, __LINE__);
            return false;
        }
        return condition->execute(item);
    }

private Q_SLOTS:
    void initTestCase() {
        // The string match operators are known once a match mode has been created, as the UI does
        [[maybe_unused]] StringMatchMode mode(StringMatchMode::WildcardMatch);

        defs_       = Defs::create();
        auto suite  = defs_->add_suite("s");
        auto family = suite->add_family("f");
        auto task   = family->add_task("t");
        task->addLabel(Label("info", "running"));

        server_ = std::make_unique<VServer>(nullptr);
        suite_  = std::make_unique<VSuiteNode>(server_.get(), suite);
        family_ = std::make_unique<VFamilyNode>(suite_.get(), family);
        task_   = std::make_unique<VTaskNode>(family_.get(), task);
    }

    void the_label_type_is_registered() {
        auto* type = VAttributeType::find("label");
        QVERIFY(type != nullptr);
        QCOMPARE(QString::fromStdString(type->strName()), QString("label"));
    }

    void a_node_with_a_label_shows_it() {
        auto* attribute = attribute_of(task_.get(), "label");
        QVERIFY(attribute != nullptr);
        QCOMPARE(attribute->data(), (QStringList{"label", "info", "running"}));
        QCOMPARE(attribute->type()->definition(attribute->data()), QString("label info 'running'"));
        QCOMPARE(attribute->type()->toolTip(attribute->data()),
                 QString("<b>Type:</b> Label<br><b>Name:</b> info<br><b>Value:</b> running"));
    }

    void a_node_without_a_label_shows_none() { QVERIFY(attribute_of(family_.get(), "label") == nullptr); }

    void labels_are_found_by_type_name_and_value() {
        auto* attribute = attribute_of(task_.get(), "label");
        QVERIFY(attribute != nullptr);
        QVERIFY(holds("label", attribute));
        QVERIFY(holds("label_name = 'info'", attribute));
        QVERIFY(holds("label_value = 'run*'", attribute));
        QVERIFY(!holds("label_value = 'done'", attribute));
    }

    void parsed_expressions_release_every_condition_data() {
        QTest::addColumn<QString>("expression");
        QTest::addColumn<bool>("parsed");
        QTest::newRow("empty") << "" << true;
        QTest::newRow("operand") << "task" << true;
        QTest::newRow("operator") << "task or family" << true;
        QTest::newRow("nested") << "(task or family) and not aborted" << true;
        QTest::newRow("string match") << "label_name = 'info'" << true;
        QTest::newRow("operands without operator") << "task family" << true;
        QTest::newRow("unknown token") << "task or nosuchtoken" << true;
        QTest::newRow("unknown token nested") << "(task or nosuchtoken) and family" << true;
        QTest::newRow("unbalanced") << "( task or family" << true;
        QTest::newRow("missing operands") << "task and" << false;
        QTest::newRow("missing operands after unwinding") << "task and family or" << false;
        QTest::newRow("missing operands nested") << "task and (family or)" << false;
        QTest::newRow("empty nested") << "not ( )" << false;
    }

    void parsed_expressions_release_every_condition() {
        QFETCH(QString, expression);
        QFETCH(bool, parsed);
        const long before = BaseNodeCondition::alive();
        {
            std::unique_ptr<BaseNodeCondition> condition(
                NodeExpressionParser::instance()->parseWholeExpression(expression.toStdString()));
            QCOMPARE(condition != nullptr, parsed);
        }
        QCOMPARE(BaseNodeCondition::alive(), before);
    }

    void cleanupTestCase() {
        // Children first, then the server, then the definitions they refer to
        task_.reset();
        family_.reset();
        suite_.reset();
        server_.reset();
        defs_.reset();
    }
};

int run_test_attributes(int argc, char** argv) {
    TestAttributes test;
    return QTest::qExec(&test, argc, argv);
}

const QMetaObject* meta_test_attributes() {
    return &TestAttributes::staticMetaObject;
}

#include "TestAttributes.moc"
