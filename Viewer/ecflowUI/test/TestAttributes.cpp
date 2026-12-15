// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <array>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <QtTest>

#include "NodeExpression.hpp"
#include "StringMatchMode.hpp"
#include "TestSuites.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "VNode.hpp"
#include "VRepeatAttr.hpp"
#include "VTaskNode.hpp"
#include "ecflow/attribute/AutoArchiveAttr.hpp"
#include "ecflow/attribute/AutoCancelAttr.hpp"
#include "ecflow/attribute/DateAttr.hpp"
#include "ecflow/attribute/LateAttr.hpp"
#include "ecflow/attribute/Permissions.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/attribute/QueueAttr.hpp"
#include "ecflow/attribute/RepeatAttr.hpp"
#include "ecflow/attribute/TimeAttr.hpp"
#include "ecflow/node/AutoRestoreAttr.hpp"
#include "ecflow/node/AvisoAttr.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/InLimit.hpp"
#include "ecflow/node/Limit.hpp"
#include "ecflow/node/MirrorAttr.hpp"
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

    ///
    /// @brief Builds begun definitions holding at least one attribute of every type shown by ecFlowUI, with both a
    ///        trigger and a complete on one task, an Aviso on another, and a Mirror on a third.
    ///
    /// The definitions are begun before the Aviso and the Mirror are added, so that the time attributes have a calendar
    /// and neither attribute starts watching.
    ///
    /// @return The definitions.
    ///
    static defs_ptr every_attribute_type() {
        auto defs  = Defs::create();
        auto suite = defs->add_suite("s");
        suite->add_autoarchive(ecf::AutoArchiveAttr(1));
        suite->add_permissions(ecf::Permissions::parse_cli("alice:r"));
        suite->addLimit(Limit("lim", 5)); // of the same name as the limit of the family
        auto family = suite->add_family("f");
        family->add_autorestore(ecf::AutoRestoreAttr(std::vector<std::string>{"/s/f"}));
        family->addAutoCancel(ecf::AutoCancelAttr(1));
        family->addLimit(Limit("lim", 10));
        family->addLimit(Limit("limit", 10)); // named after its type
        family->addVariable(Variable("V", "1"));

        auto task = family->add_task("t");
        task->addLabel(Label("info", "running"));
        task->addMeter(Meter("m", 0, 100));
        task->addEvent(Event("e"));
        task->addRepeat(RepeatInteger("r", 0, 10, 1));
        task->add_trigger("1 == 1");
        task->add_complete("1 == 0");
        task->addDate(DateAttr(1, 1, 2026));
        task->addTime(ecf::TimeAttr(10, 0));
        ecf::LateAttr late;
        late.add_submitted(0, 15);
        task->addLate(late);
        task->addInLimit(InLimit("lim", "/s/f"));
        task->addInLimit(InLimit("lim", "/s"));
        task->add_queue(QueueAttr("q", {"a", "b"}));
        task->addPersona(ecf::PersonaAttr::create("alice"));

        defs->beginAll();

        auto notified = family->add_task("notified");
        notified->addAviso(ecf::AvisoAttr{
            nullptr, "A", R"({ "event": "mars" })", ecf::AvisoAttr::default_url, 0, ecf::AvisoAttr::default_auth, ""});
        auto mirrored = family->add_task("mirrored");
        mirrored->addMirror(ecf::MirrorAttr{nullptr, "M", "/remote/t", "host", "3141", "60", false, "", "", false});
        return defs;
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

    ///
    /// @brief Checks that the data of every attribute shown, as a search result keeps it (first line only), finds that
    ///        attribute again, so that the result selects the attribute rather than its node; and that data describing
    ///        no attribute of a node find none.
    ///
    void search_results_find_their_attribute() {
        auto defs   = every_attribute_type();
        auto suite  = defs->findSuite("s");
        auto family = suite->findFamily("f");

        VServer server(nullptr);
        VSuiteNode vsuite(&server, suite);
        VFamilyNode vfamily(&vsuite, family);
        VTaskNode vtask(&vfamily, family->findTask("t"));
        VTaskNode vnotified(&vfamily, family->findTask("notified"));
        VTaskNode vmirrored(&vfamily, family->findTask("mirrored"));

        std::set<std::string> types;
        for (VNode* node : std::initializer_list<VNode*>{&vsuite, &vfamily, &vtask, &vnotified, &vmirrored}) {
            for (auto* attribute : node->attr()) {
                types.insert(attribute->typeName());
                for (bool firstLine : {false, true}) {
                    const QStringList data = attribute->data(firstLine);
                    QVERIFY2(attribute->sameAs(data), qPrintable(data.join(' ')));
                    QVERIFY2(node->findAttribute(data) == attribute, qPrintable(data.join(' ')));
                }
            }
        }
        for (auto* type : VAttributeType::types()) {
            QVERIFY2(types.count(type->strName()) == 1, type->strName().c_str());
        }

        // Data describing no attribute of the node: another name, another type of the same name, or no name at all
        QVERIFY(vnotified.findAttribute(QStringList{"aviso", "B"}) == nullptr);
        QVERIFY(vnotified.findAttribute(QStringList{"mirror", "A"}) == nullptr);
        QVERIFY(vnotified.findAttribute(QStringList{"aviso"}) == nullptr);
    }

    ///
    /// @brief Checks that a saved selection of a type held once per node, written with an empty name by earlier
    ///        versions, still finds the attribute.
    ///
    void saved_selections_with_an_empty_name_find_their_attribute() {
        auto defs   = every_attribute_type();
        auto suite  = defs->findSuite("s");
        auto family = suite->findFamily("f");

        VServer server(nullptr);
        VSuiteNode vsuite(&server, suite);
        VFamilyNode vfamily(&vsuite, family);
        VTaskNode vtask(&vfamily, family->findTask("t"));

        const std::array<std::pair<VNode*, const char*>, 4> unnamed{
            {{&vsuite, "autoarchive"}, {&vfamily, "autocancel"}, {&vfamily, "autorestore"}, {&vtask, "late"}}};
        for (const auto& [node, type] : unnamed) {
            auto* attribute = attribute_of(node, type);
            QVERIFY2(attribute != nullptr, type);
            QVERIFY2(node->findAttribute(type, "") == attribute, type);
            QVERIFY2(node->findAttribute(type, type) == attribute, type);
        }

        // Only the types that were saved with an empty name: a limit named after its type is not found
        QVERIFY(vfamily.findAttribute("limit", "") == nullptr);
        QVERIFY(vfamily.findAttribute("limit", "limit") != nullptr);
    }

    ///
    /// @brief Checks that an attribute deleted by a synchronisation, before the node is scanned again, shows neither
    ///        its data nor its name, rather than reading past the attributes of the node.
    ///
    void an_attribute_deleted_since_the_last_scan_shows_nothing() {
        auto defs   = Defs::create();
        auto suite  = defs->add_suite("s");
        auto family = suite->add_family("f");
        auto task   = family->add_task("t");
        task->addMeter(Meter("m", 0, 10, 5));
        task->addEvent(Event("e"));
        task->addLabel(Label("l", "x"));
        task->addLimit(Limit("L", 1));
        task->addVariable(Variable("V", "v"));
        task->add_queue(QueueAttr("q", {"a", "b"}));
        auto deleted = family->add_task("deleted");
        deleted->addRepeat(Repeat(RepeatDateTime("dt", "20261215T000000", "20261216T000000", "01:00:00")));
        auto replaced = family->add_task("replaced");
        replaced->addRepeat(Repeat(RepeatDateTime("dt", "20261215T000000", "20261216T000000", "01:00:00")));

        VServer server(nullptr);
        VSuiteNode vsuite(&server, suite);
        VFamilyNode vfamily(&vsuite, family);
        VTaskNode vtask(&vfamily, task);
        VTaskNode vdeleted(&vfamily, deleted);
        VTaskNode vreplaced(&vfamily, replaced);

        struct Kind
        {
            VNode* node;
            const char* type;
            const char* name;
        };
        const std::array<Kind, 8> kinds{{{&vtask, "meter", "m"},
                                         {&vtask, "event", "e"},
                                         {&vtask, "label", "l"},
                                         {&vtask, "limit", "L"},
                                         {&vtask, "var", "V"},
                                         {&vtask, "queue", "q"},
                                         {&vdeleted, "repeat", "dt"},
                                         {&vreplaced, "repeat", "dt"}}};
        std::vector<VAttribute*> attributes;
        for (const auto& kind : kinds) {
            auto* attribute = kind.node->findAttribute(kind.type, kind.name);
            QVERIFY2(attribute != nullptr, kind.type);
            QVERIFY2(!attribute->data().isEmpty(), kind.type);
            attributes.push_back(attribute);
        }

        // As a synchronisation does, before the scan that follows it; the storage released, so that a read past the
        // attributes is not served by memory left over. A repeat is deleted, another replaced by one of another kind.
        task->deleteMeter("m");
        task->deleteEvent("e");
        task->deleteLabel("l");
        task->deleteLimit("L");
        task->deleteVariable("V");
        task->delete_queue("q");
        const_cast<std::vector<Meter>&>(task->meters()).shrink_to_fit();
        const_cast<std::vector<Event>&>(task->events()).shrink_to_fit();
        const_cast<std::vector<Label>&>(task->labels()).shrink_to_fit();
        const_cast<std::vector<limit_ptr>&>(task->limits()).shrink_to_fit();
        const_cast<std::vector<Variable>&>(task->variables()).shrink_to_fit();
        const_cast<std::vector<QueueAttr>&>(task->queues()).shrink_to_fit();
        deleted->deleteRepeat();
        replaced->deleteRepeat();
        replaced->addRepeat(Repeat(RepeatInteger("dt", 0, 10, 1)));

        // No data, or an empty record (as for a label), until the scan
        for (std::size_t i = 0; i < attributes.size(); ++i) {
            const QStringList data = attributes[i]->data();
            QVERIFY2(data.isEmpty() || data.value(1).isEmpty(), qPrintable(data.join(" ")));
            QVERIFY2(!data.contains(QString(kinds[i].name)), qPrintable(data.join(" ")));
            QCOMPARE(attributes[i]->strName(), std::string());
            QCOMPARE(attributes[i]->lineNum(), 1);
        }

        // The readers of a repeat used by its editor, for the deleted and the replaced repeat
        for (std::size_t i = 6; i < attributes.size(); ++i) {
            const auto* repeat = static_cast<const VRepeatAttr*>(attributes[i]);
            QCOMPARE(repeat->endIndex(), 0);
            QCOMPARE(repeat->currentIndex(), 0);
            QCOMPARE(repeat->step(), 0);
            QCOMPARE(repeat->startValue(), QString());
            QCOMPARE(repeat->endValue(), QString());
            QCOMPARE(repeat->value(0), std::string());
        }
    }

    ///
    /// @brief Checks that a search result kept for an attribute deleted since, before the node is scanned again,
    ///        finds nothing, rather than reading past the attributes of the node.
    ///
    void search_results_of_a_deleted_attribute_find_nothing() {
        auto defs     = every_attribute_type();
        auto family   = defs->findSuite("s")->findFamily("f");
        auto notified = family->findTask("notified");
        auto mirrored = family->findTask("mirrored");

        VServer server(nullptr);
        VSuiteNode vsuite(&server, defs->findSuite("s"));
        VFamilyNode vfamily(&vsuite, family);
        VTaskNode vnotified(&vfamily, notified);
        VTaskNode vmirrored(&vfamily, mirrored);

        auto* aviso  = vnotified.findAttribute("aviso", "A");
        auto* mirror = vmirrored.findAttribute("mirror", "M");
        QVERIFY(aviso != nullptr);
        QVERIFY(mirror != nullptr);
        const QStringList kept_aviso  = aviso->data(true);
        const QStringList kept_mirror = mirror->data(true);

        auto task = family->findTask("t");
        VTaskNode vtask(&vfamily, task);
        auto* first  = vtask.findAttribute(QStringList{"limiter", "lim", "/s/f"});
        auto* second = vtask.findAttribute(QStringList{"limiter", "lim", "/s"});
        QVERIFY(first != nullptr);
        QVERIFY(second != nullptr);
        QVERIFY(first != second);
        const QStringList kept_first  = first->data(true);
        const QStringList kept_second = second->data(true);

        // The attributes held once per node, with the results kept for them
        auto* suite = defs->findSuite("s").get();
        const std::array<std::pair<VNode*, const char*>, 6> singletons{{{&vsuite, "autoarchive"},
                                                                        {&vsuite, "permissions"},
                                                                        {&vfamily, "autocancel"},
                                                                        {&vfamily, "autorestore"},
                                                                        {&vtask, "late"},
                                                                        {&vtask, "persona"}}};
        std::vector<std::pair<VAttribute*, QStringList>> kept_singletons;
        for (const auto& [node, type] : singletons) {
            auto* attribute = attribute_of(node, type);
            QVERIFY2(attribute != nullptr, type);
            kept_singletons.emplace_back(attribute, attribute->data(true));
        }

        // The trigger and the complete of the task, with the results kept for them
        auto* trigger  = vtask.findAttribute(QStringList{"trigger", "0", "1 == 1"});
        auto* complete = vtask.findAttribute(QStringList{"trigger", "1", "1 == 0"});
        QVERIFY(trigger != nullptr);
        QVERIFY(complete != nullptr);
        QVERIFY(trigger != complete);
        const QStringList kept_trigger  = trigger->data(true);
        const QStringList kept_complete = complete->data(true);

        notified->deleteAviso("A");
        mirrored->deleteMirror("M");
        task->deleteInlimit("/s:lim");
        suite->deleteAutoArchive();
        suite->set_permissions(nullptr);
        family->deleteAutoCancel();
        family->deleteAutoRestore();
        task->deleteLate();
        task->deletePersona();
        task->deleteTrigger();
        task->deleteComplete();
        QVERIFY(!aviso->sameAs(kept_aviso));
        QVERIFY(vnotified.findAttribute(kept_aviso) == nullptr);
        QVERIFY(!mirror->sameAs(kept_mirror));
        QVERIFY(vmirrored.findAttribute(kept_mirror) == nullptr);
        // A deleted Aviso or Mirror shows its type only, a deleted inlimit nothing
        QCOMPARE(aviso->data(true), QStringList{"aviso"});
        QCOMPARE(mirror->data(true), QStringList{"mirror"});
        QVERIFY(second->data(false).isEmpty());
        QVERIFY(second->data(true).isEmpty());
        QVERIFY(!second->sameAs(QStringList{"limiter", "", "/s"}));
        // Their data hold no value for any search key, which a search condition reads without going past the data
        for (auto* deleted : std::array<VAttribute*, 3>{aviso, mirror, second}) {
            for (const auto& key : deleted->type()->searchKeys()) {
                std::string value = "unchanged";
                QVERIFY2(!deleted->value(key.toStdString(), value), qPrintable(key));
                QCOMPARE(value, std::string("unchanged"));
            }
        }

        // A deleted attribute held once per node is named no longer, so its kept result finds nothing
        for (std::size_t i = 0; i < singletons.size(); ++i) {
            const auto& [attribute, kept] = kept_singletons.at(i);
            QVERIFY2(attribute->strName().empty(), singletons.at(i).second);
            QVERIFY2(!attribute->sameAs(kept), singletons.at(i).second);
            QVERIFY2(singletons.at(i).first->findAttribute(kept) == nullptr, singletons.at(i).second);
            // nor by a path saved with an empty name
            QVERIFY2(singletons.at(i).first->findAttribute(singletons.at(i).second, "") == nullptr,
                     singletons.at(i).second);
        }
        QVERIFY(!trigger->sameAs(kept_trigger));
        QVERIFY(!complete->sameAs(kept_complete));
        QVERIFY(vtask.findAttribute(kept_trigger) == nullptr);
        QVERIFY(vtask.findAttribute(kept_complete) == nullptr);

        // The deleted inlimit is found nowhere, while the other one, of the same name, still is
        QVERIFY(!second->sameAs(kept_second));
        QVERIFY(vtask.findAttribute(kept_second) == nullptr);
        QCOMPARE(vtask.findAttribute(kept_first), first);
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
