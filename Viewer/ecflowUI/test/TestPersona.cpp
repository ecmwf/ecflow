// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <QDialogButtonBox>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QtTest>

#include "Highlighter.hpp"
#include "MenuHandler.hpp"
#include "NodeExpression.hpp"
#include "OverviewItemWidget.hpp"
#include "OverviewProvider.hpp"
#include "PersonaEditor.hpp"
#include "StringMatchMode.hpp"
#include "TestMenuConfiguration.hpp"
#include "TestSuites.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "VConfig.hpp"
#include "VFilter.hpp"
#include "VInfo.hpp"
#include "VNode.hpp"
#include "VPersonaAttr.hpp"
#include "VReply.hpp"
#include "VTaskNode.hpp"
#include "VariableModelData.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"
#include "ecflow/node/Alias.hpp"
#include "ecflow/node/Defs.hpp"
#include "ecflow/node/Family.hpp"
#include "ecflow/node/Suite.hpp"
#include "ecflow/node/Task.hpp"

namespace {

class Selection;

///
/// @brief A visitor of the selections of the tests, as the providers of the panels visit those of ecFlowUI.
///
class SelectionVisitor {
public:
    virtual ~SelectionVisitor()               = default;
    virtual void visitSelection(Selection* s) = 0;
};

///
/// @brief The selection of a node or of one of its attributes, as ecFlowUI holds it, without a server (the tests have
///        no connection); the panels and editors read it as they read a selection.
///
class Selection : public VInfo {
public:
    explicit Selection(VNode* node, VAttribute* attribute = nullptr)
        : VInfo(nullptr, node, attribute) {}

    bool isNode() override { return attr_ == nullptr; }
    bool isAttribute() override { return attr_ != nullptr; }
    bool isEmpty() override { return false; }
    bool hasData() const override { return node_ != nullptr; }
    void accept(VInfoVisitor* v) override {
        if (auto* visitor = dynamic_cast<SelectionVisitor*>(v); visitor) {
            visitor->visitSelection(this);
        }
    }
    std::string path() override { return node_ ? node_->absNodePath() : std::string{}; }
    std::string name() override { return node_ ? node_->strName() : std::string{}; }
    std::string nodePath() override { return path(); }
    VItem* item() const override { return attr_ ? static_cast<VItem*>(attr_) : node_; }
};

/// @brief Supplies the table's node blocks without opening a connection to a real server.
class VariableTable : public VariableModelDataHandler {
public:
    /// @brief Creates the blocks in the order used by the Variables table.
    /// @param[in] nodes The selected node followed by its ancestors.
    explicit VariableTable(std::initializer_list<VNode*> nodes) {
        for (auto* node : nodes) {
            data_.push_back(new VariableModelData(std::make_shared<Selection>(node)));
        }
        updateShadowed();
    }
};

///
/// @brief The provider of the overview panel, writing the overview of the node selected as its provider does for a
///        node of a server (OverviewProvider::visit), which the tests have not.
///
class PanelProvider : public OverviewProvider, public SelectionVisitor {
public:
    explicit PanelProvider(InfoPresenter* owner)
        : OverviewProvider(owner) {}
    void visitSelection(Selection* s) override {
        reply_->reset();
        std::stringstream ss;
        nodeText(s->node(), std::nullopt, ss);
        reply_->text(ss.str());
        owner_->infoReady(reply_);
    }
};

///
/// @brief The overview panel, showing a node as when it is selected, with its text open to the test.
///
class Panel : public OverviewItemWidget {
public:
    Panel() {
        // The provider of the panel replaced, with its registration, which the panel uses until its destruction
        infoProviders_.erase(std::remove(infoProviders_.begin(), infoProviders_.end(), infoProvider_),
                             infoProviders_.end());
        delete infoProvider_;
        infoProvider_ = new PanelProvider(this); // registers itself
    }
    void show_node(VNode* node) {
        info_     = std::make_shared<Selection>(node);
        active_   = true;
        selected_ = true;
    }
    void mark() { textEdit_->setPlainText("not reloaded"); }
    bool reloaded() const { return textEdit_->toPlainText() != "not reloaded"; }
    QString text() const { return textEdit_->toPlainText(); }
};

///
/// @brief The editor of a Persona, with the commands it would run captured rather than sent.
///
class Editor : public PersonaEditor {
public:
    using PersonaEditor::PersonaEditor;
    std::vector<std::vector<std::string>> sent;

protected:
    void dispatch(const std::vector<std::string>& command) override { sent.push_back(command); }
};

///
/// @brief Defines properties in the configuration of ecFlowUI, without reading its files: those need the directories
///        of an installation and the settings of the user, which VConfig::init() reads.
///
class Configuration : public VConfig {
public:
    ///
    /// @brief Defines a property, and the groups leading to it, without a value; a property already defined is kept.
    ///
    /// @param[in] path The path of the property, its components separated by '.'; at least a group and a name.
    ///
    static void define(const std::string& path) {
        // The protected member reached through this class, as a pointer to a member of VConfig
        std::vector<VProperty*> VConfig::* groups = &Configuration::groups_;
        std::vector<std::string> names;
        for (std::size_t start = 0, end = 0; end != std::string::npos; start = end + 1) {
            end = path.find('.', start);
            names.push_back(path.substr(start, end - start));
        }
        auto& all       = VConfig::instance()->*groups;
        const auto it   = std::find_if(all.begin(), all.end(), [&](VProperty* g) { return g->strName() == names[0]; });
        VProperty* node = it != all.end() ? *it : all.emplace_back(new VProperty(names[0]));
        for (std::size_t i = 1; i < names.size(); ++i) {
            VProperty* child = node->findChild(QString::fromStdString(names[i]));
            if (!child) {
                child = new VProperty(names[i]);
                node->addChild(child);
            }
            node = child;
        }
    }
};

} // namespace

///
/// @brief Checks the Persona of ecFlowUI: its attribute type, the data shown, the filter and the search, the
///        information panel and its refresh on changes of ancestors, the commands and the menus.
///
class TestPersona : public QObject {
    Q_OBJECT

private:
    ///
    /// The definitions shown: /s (persona alice), /s/f (none), /s/f/t (persona bob), with the alias /s/f/t/a
    ///
    defs_ptr defs_;
    suite_ptr suite_node_;
    family_ptr family_node_;
    task_ptr task_node_;
    alias_ptr alias_node_;
    std::unique_ptr<VServer> server_;
    // Owned here: a server deletes only the nodes it scanned itself, and a node never deletes its children
    std::unique_ptr<VNode> suite_;
    std::unique_ptr<VNode> family_;
    std::unique_ptr<VNode> task_;
    std::unique_ptr<VNode> alias_;

    ///
    /// @brief Returns the Persona attribute shown for a node.
    ///
    /// @param[in] node The node.
    /// @return The attribute, or nullptr when the node shows none.
    ///
    static VAttribute* persona_of(VNode* node) {
        for (auto* attribute : node->attr()) {
            if (attribute->type() == VAttributeType::find("persona")) {
                return attribute;
            }
        }
        return nullptr;
    }

    ///
    /// @brief Tells whether a node expression, as the search and the menus write it, holds for an item.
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
    /// @brief Reads a configuration file of ecFlowUI.
    ///
    /// @param[in] path The path of the file.
    /// @return Its content, as a JSON object; empty, the test failing, when it cannot be read.
    ///
    static QJsonObject configuration(const char* path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QTest::qFail((std::string("Cannot read ") + path).c_str(), __FILE__, __LINE__);
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }

private Q_SLOTS:
    void initTestCase() {
        // The rules of the highlighter of the panels, read from the file ecFlowUI reads at start-up
        Highlighter::init(ECF_TEST_UI_HIGHLIGHTER);

        // The properties of the automatic search, required by the text of a panel; without values, nothing is searched
        for (const char* name : {"performSearch", "searchMode", "searchText", "searchFrom", "caseSensitive"}) {
            Configuration::define(std::string("panel.output.automaticSearch.") + name);
        }

        // The string match operators are known once a match mode has been created, as the UI does
        [[maybe_unused]] StringMatchMode mode(StringMatchMode::WildcardMatch);

        defs_        = Defs::create();
        suite_node_  = defs_->add_suite("s");
        family_node_ = suite_node_->add_family("f");
        task_node_   = family_node_->add_task("t");
        alias_node_  = task_node_->add_alias("a");
        suite_node_->addPersona(ecf::PersonaAttr::create("alice"));
        task_node_->addPersona(ecf::PersonaAttr::create("bob"));

        server_ = std::make_unique<VServer>(nullptr);
        suite_  = std::make_unique<VSuiteNode>(server_.get(), suite_node_);
        family_ = std::make_unique<VFamilyNode>(suite_.get(), family_node_);
        task_   = std::make_unique<VTaskNode>(family_.get(), task_node_);
        alias_  = std::make_unique<VAliasNode>(task_.get(), alias_node_);
    }

    void the_type_is_registered() {
        auto* type = VAttributeType::find("persona");
        QVERIFY(type != nullptr);
        QCOMPARE(QString::fromStdString(type->strName()), QString("persona"));
    }

    void a_node_with_a_persona_shows_it() {
        auto* attribute = persona_of(suite_.get());
        QVERIFY(attribute != nullptr);
        QCOMPARE(attribute->data(), (QStringList{"persona", "alice"}));
        QCOMPARE(attribute->type()->definition(attribute->data()), QString("persona alice"));
        QCOMPARE(attribute->type()->toolTip(attribute->data()), QString("<b>Type:</b> Persona<br><b>Value:</b> alice"));

        std::string value;
        QVERIFY(attribute->value("persona_value", value));
        QCOMPARE(QString::fromStdString(value), QString("alice"));
    }

    void a_node_without_a_persona_of_its_own_shows_none() {
        QVERIFY(persona_of(family_.get()) == nullptr); // inherited, not shown as an attribute
        QVERIFY(persona_of(alias_.get()) == nullptr);  // an alias holds none
        QVERIFY(persona_of(server_.get()) == nullptr);
    }

    void the_attribute_filter_shows_and_hides_personas() {
        AttributeFilter filter;
        auto* type = VAttributeType::find("persona");
        QVERIFY(std::find(filter.all().begin(), filter.all().end(), type) != filter.all().end());
        filter.setCurrent(std::vector<std::string>{"persona", "label"}, false);
        QVERIFY(filter.isSet("persona"));
        filter.setCurrent(std::vector<std::string>{"label"}, false);
        QVERIFY(!filter.isSet("persona"));

        // Shown by default, and offered among the attributes of the tree view
        const auto tree = configuration(ECF_TEST_UI_VIEW_CONF)
                              .value("view")
                              .toObject()
                              .value("tree")
                              .toObject()
                              .value("defaultAttributes")
                              .toObject();
        QVERIFY(tree.value("default").toString().split('/').contains("persona"));
        QVERIFY(tree.value("values").toString().split('/').contains("persona"));
    }

    void a_persona_found_by_the_search_is_selected_as_an_attribute() {
        // A result of the search holds the data of the attribute found, from which the attribute is recovered
        auto* attribute = persona_of(task_.get());
        QVERIFY(attribute != nullptr);
        QVERIFY(attribute->sameAs(attribute->data()));
        QCOMPARE(task_->findAttribute(attribute->data()), attribute);
        QVERIFY(task_->findAttribute(QStringList{"persona", "alice"}) == attribute); // whatever the user found then
        QVERIFY(task_->findAttribute(QStringList{"label", "persona"}) == nullptr);
    }

    void the_search_finds_the_persona_held_by_a_node_itself() {
        QVERIFY(holds("has_persona", suite_.get()));
        QVERIFY(!holds("has_persona", family_.get())); // inherited, not held
        QVERIFY(holds("has_persona", task_.get()));
        QVERIFY(!holds("has_persona", alias_.get()));
        QVERIFY(holds("not has_persona", family_.get()));
        QVERIFY(!holds("has_persona", server_.get()));

        auto* attribute = persona_of(task_.get());
        QVERIFY(attribute != nullptr);
        QVERIFY(holds("persona", attribute));
        QVERIFY(holds("persona_value = 'bob'", attribute));
        QVERIFY(holds("persona_value = 'b*'", attribute));
        QVERIFY(!holds("persona_value = 'alice'", attribute));

        // Offered by the search dialog
        const auto query      = configuration(ECF_TEST_UI_QUERY_CONF);
        const auto nodes      = query.value("node_query").toObject();
        const auto attributes = query.value("attribute_query").toObject();
        QVERIFY(nodes.value("flag").toObject().value("values").toString().split('|').contains("has_persona"));
        QVERIFY(attributes.value("attribute").toObject().value("values").toString().split('|').contains("persona"));
        QVERIFY(attributes.value("persona").toObject().contains("persona_value"));
    }

    void the_panel_shows_the_effective_persona_and_its_origin() {
        QCOMPARE(QString::fromStdString(VPersonaAttr::effective_persona(*family_node_)), QString("alice (from /s)"));
        QCOMPARE(QString::fromStdString(VPersonaAttr::effective_persona(*task_node_)), QString("bob (from /s/f/t)"));
        QCOMPARE(QString::fromStdString(VPersonaAttr::effective_persona(*alias_node_)), QString("bob (from /s/f/t)"));

        // Without any Persona on the path, none: the commands run as the server account
        auto other = Defs::create();
        auto lone  = other->add_suite("lone");
        QCOMPARE(QString::fromStdString(VPersonaAttr::effective_persona(*lone)), QString("<n/a>"));
    }

    void the_panel_text_holds_the_effective_persona() {
        auto text = [](VNode* node) {
            std::stringstream f;
            OverviewProvider::nodeText(node, std::nullopt, f);
            return QString::fromStdString(f.str());
        };
        QVERIFY(text(suite_.get()).contains("persona : alice (from /s)\n"));
        QVERIFY(text(family_.get()).contains("persona : alice (from /s)\n"));
        QVERIFY(text(task_.get()).contains("persona : bob (from /s/f/t)\n"));
        QVERIFY(text(alias_.get()).contains("persona : bob (from /s/f/t)\n"));

        auto other = Defs::create();
        auto lone  = other->add_suite("lone");
        VServer server(nullptr);
        auto node = std::make_unique<VSuiteNode>(&server, lone);
        QVERIFY(text(node.get()).contains("persona : <n/a>\n"));
    }

    /// @brief Shows a failed command and its Persona even when the task is still active.
    void the_panel_shows_command_failures_without_an_abort() {
        auto defs  = Defs::create();
        auto suite = defs->add_suite("running");
        auto task  = suite->add_task("job");
        task->set_state(NState::ACTIVE);
        task->set_command_failure(ecf::Flag::KILLCMD_FAILED, "ECF_KILL_CMD as Persona alice exited with status 3");
        task->set_command_failure(ecf::Flag::STATUSCMD_FAILED,
                                  "ECF_STATUS_CMD as the default Persona bob\r\nexited\nwith status 4");
        VServer server(nullptr);
        VSuiteNode suiteView(&server, suite);
        VTaskNode taskView(&suiteView, task);
        std::stringstream text;
        OverviewProvider::nodeText(&taskView, std::nullopt, text);
        const auto overview = QString::fromStdString(text.str());
        QVERIFY(overview.contains("command failed : ECF_KILL_CMD as Persona alice exited with status 3\n"));
        QVERIFY(overview.contains("command failed : ECF_STATUS_CMD as the default Persona bob exited with status 4\n"));
        QVERIFY(!overview.contains("aborted reason :"));
    }

    /// @brief Provides both layouts of the Info panel header.
    void the_persona_header_aligns_and_highlights_like_the_other_headers_data() {
        QTest::addColumn<bool>("withPermissions");
        QTest::newRow("without Permissions") << false;
        QTest::newRow("with Permissions") << true;
    }

    /// @brief Checks the column and highlighting of the rendered Persona row and the styling of the attribute.
    void the_persona_header_aligns_and_highlights_like_the_other_headers() {
        QFETCH(bool, withPermissions);
        std::optional<std::string> permissions;
        if (withPermissions) {
            permissions = "alice:r";
        }
        std::stringstream text;
        OverviewProvider::nodeText(suite_.get(), permissions, text);

        QTextDocument document;
        Highlighter highlighter(&document, "info");
        document.setPlainText(QString::fromStdString(text.str()));
        highlighter.rehighlight();

        const QTextBlock nameBlock    = document.firstBlock();
        const QTextBlock personaBlock = document.find("persona ").block();
        QVERIFY(personaBlock.isValid());
        QCOMPARE(personaBlock.text().indexOf(':'), nameBlock.text().indexOf(':'));
        if (withPermissions) {
            const QTextBlock permissionsBlock = document.find("permissions ").block();
            QVERIFY(permissionsBlock.isValid());
            QCOMPARE(personaBlock.text().indexOf(':'), permissionsBlock.text().indexOf(':'));
        }

        auto formats = [](const QTextBlock& block) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
            return block.layout()->formats();
#else
            return block.layout()->additionalFormats();
#endif
        };
        const QString attributePrefix   = "  persona ";
        const QTextBlock attributeBlock = document.find(attributePrefix + "alice").block();
        QVERIFY(attributeBlock.isValid());
        const auto name      = formats(nameBlock);
        const auto header    = formats(personaBlock);
        const auto attribute = formats(attributeBlock);
        QCOMPARE(name.size(), 1);
        QCOMPARE(header.size(), 1);
        QCOMPARE(header.front().start, name.front().start);
        QCOMPARE(header.front().length, name.front().length);
        QCOMPARE(header.front().format, name.front().format);
        QCOMPARE(attribute.size(), 1);
        QCOMPARE(attribute.front().start, 0);
        QCOMPARE(attribute.front().length, attributePrefix.size());
        QCOMPARE(attribute.front().format.foreground().color(), QColor(136, 0, 136));
    }

    /// @brief Checks that the Variables table uses the effective account supplied by the connected server.
    void the_variables_panel_shows_the_generated_persona() {
        auto defs = Defs::create();
        defs->restore_from_string("defs_state NET persona_default:ZGVmYXVsdA==\n"
                                  "suite s\n"
                                  "  family f\n"
                                  "    persona alice\n"
                                  "    task t\n"
                                  "      edit ECF_PERSONA stale\n"
                                  "    task collision\n"
                                  "      repeat integer ECF_PERSONA 1 2\n"
                                  "      edit ECF_PERSONA stale_repeat\n"
                                  "  endfamily\n"
                                  "  task default_task\n"
                                  "endsuite\n");
        VSuiteNode suite(server_.get(), defs->findAbsNode("/s"));
        VFamilyNode family(&suite, defs->findAbsNode("/s/f"));
        VTaskNode inherited(&family, defs->findAbsNode("/s/f/t"));
        VTaskNode collision(&family, defs->findAbsNode("/s/f/collision"));
        VTaskNode fallback(&suite, defs->findAbsNode("/s/default_task"));
        auto alias_node = std::static_pointer_cast<Task>(inherited.node())->add_alias("a");
        VAliasNode inherited_alias(&inherited, alias_node);
        const auto name = "ECF_PERSONA";

        VariableTable table{&inherited_alias, &inherited, &family, &suite};
        auto* inherited_data = table.data(1);
        QVERIFY(inherited_data->isGenVar(name));
        QCOMPARE(inherited_data->indexOf(name, false), -1);
        bool found = false;
        QCOMPARE(inherited_data->value(name, found), std::string("alice"));
        QVERIFY(found);
        QVERIFY(inherited_data->isReadOnly(name));
        QCOMPARE(table.data(0)->value(name, found), std::string("alice"));
        QVERIFY(found);

        VariableModelData repeating(std::make_shared<Selection>(&collision));
        QCOMPARE(repeating.value(name, found), std::string("alice"));
        QVERIFY(found);
        int account_rows = 0;
        for (int row = 0; row < repeating.varNum(); ++row) {
            account_rows += repeating.name(row) == name;
        }
        QCOMPARE(account_rows, 1);

        VariableModelData fallback_data(std::make_shared<Selection>(&fallback));
        QVERIFY(fallback_data.isGenVar(name));
        QCOMPARE(fallback_data.value(name, found), std::string("default"));
        QVERIFY(found);

        VariableModelData family_data(std::make_shared<Selection>(&family));
        QVERIFY(!family_data.hasName(name));

        std::string full_sync;
        defs->write_to_string(full_sync, PrintStyle::NET);
        auto client_defs = Defs::create();
        client_defs->restore_from_string(full_sync);
        QVERIFY(client_defs->server_state().persona_default() == std::optional<std::string>("default"));

        auto filtered_defs = Defs::create();
        filtered_defs->copy_defs_state_only(defs);
        QVERIFY(filtered_defs->server_state().persona_default() == client_defs->server_state().persona_default());

        // Checkpoints should not restore an earlier instance's execution configuration.
        std::string checkpoint;
        defs->write_to_string(checkpoint, PrintStyle::MIGRATE);
        auto restored = Defs::create();
        restored->restore_from_string(checkpoint);
        QVERIFY(!restored->server_state().persona_default());

        defs->server_state().set_persona_default(std::string{});
        defs->write_to_string(full_sync, PrintStyle::NET);
        client_defs->restore_from_string(full_sync);
        QVERIFY(client_defs->server_state().persona_default() == std::optional<std::string>(""));
        VariableModelData no_fallback(std::make_shared<Selection>(&fallback));
        QVERIFY(!no_fallback.hasName(name));
        QCOMPARE(inherited_data->value(name, found), std::string("alice"));
        QVERIFY(found);

        family.node()->deletePersona();
        QVERIFY(inherited.refreshGeneratedPersonaAttribute());
        QVERIFY(!inherited.findAttribute("genvar", name));
        QVERIFY(table.nodeChanged(&family, {ecf::Aspect::PERSONA, ecf::Aspect::ADD_REMOVE_ATTR}));
        QVERIFY(!table.data(0)->hasName(name));
        QVERIFY(!inherited_data->isGenVar(name));
        QCOMPARE(inherited_data->value(name, found), std::string("stale"));
        QVERIFY(found);

        family.node()->addPersona(ecf::PersonaAttr::create("bob"));
        QVERIFY(inherited.refreshGeneratedPersonaAttribute());
        QVERIFY(inherited.findAttribute("genvar", name));
        QVERIFY(table.nodeChanged(&family, {ecf::Aspect::PERSONA, ecf::Aspect::ADD_REMOVE_ATTR}));
        QCOMPARE(table.data(0)->value(name, found), std::string("bob"));
        QVERIFY(found);

        defs->server_state().set_persona_default(std::nullopt);
        VariableModelData disabled(std::make_shared<Selection>(&inherited));
        QVERIFY(!disabled.isGenVar(name));
        QCOMPARE(disabled.value(name, found), std::string("stale"));
        QVERIFY(found);
        QVERIFY(!disabled.isReadOnly(name));
        VariableModelData ordinary_user(std::make_shared<Selection>(&collision));
        QCOMPARE(ordinary_user.value(name, found), std::string("stale_repeat"));
        QVERIFY(found);
        std::string queried;
        QVERIFY(collision.node()->findParentVariableValue(name, queried));
        QCOMPARE(queried, std::string("stale_repeat"));
        std::string substituted = "%ECF_PERSONA%";
        QVERIFY(collision.node()->variableSubstitution(substituted));
        QCOMPARE(substituted, std::string("stale_repeat"));
        collision.node()->deleteVariable(name);
        VariableModelData ordinary_repeat(std::make_shared<Selection>(&collision));
        QVERIFY(ordinary_repeat.isGenVar(name));
        QVERIFY(!ordinary_repeat.isGeneratedPersona(name));
        QVERIFY(!ordinary_repeat.isReadOnly(name));
        defs->write_to_string(full_sync, PrintStyle::NET);
        client_defs->restore_from_string(full_sync);
        QVERIFY(!client_defs->server_state().persona_default());
    }

    void an_open_panel_reloads_on_the_changes_that_affect_it() {
        const std::vector<ecf::Aspect::Type> persona{ecf::Aspect::PERSONA};
        const std::vector<ecf::Aspect::Type> label{ecf::Aspect::LABEL};
        Panel panel;
        // Whether the panel showing a node reloads when another is notified as changed, as the server notifies it
        auto reloads = [&panel](VNode* shown, VNode* changed, const std::vector<ecf::Aspect::Type>& aspects) {
            panel.show_node(shown);
            panel.mark();
            panel.notifyBeginNodeChange(changed, aspects, VNodeChange{});
            return panel.reloaded();
        };

        QVERIFY(reloads(family_.get(), family_.get(), label));  // the node itself
        QVERIFY(reloads(family_.get(), suite_.get(), persona)); // the Persona in effect, of an ancestor
        QVERIFY(!reloads(family_.get(), suite_.get(), label));  // another change of an ancestor
        QVERIFY(!reloads(task_.get(), suite_.get(), persona));  // overridden by the task
        QVERIFY(reloads(alias_.get(), task_.get(), persona));   // the task of an alias
        QVERIFY(!reloads(task_.get(), alias_.get(), persona));  // not an ancestor
    }

    void an_open_panel_shows_the_effective_persona_as_its_ancestors_change() {
        const std::vector<ecf::Aspect::Type> persona{ecf::Aspect::PERSONA};
        // The panel of the task and that of its alias, open; the Personas of the fixture restored at the end
        Panel task_panel;
        Panel alias_panel;
        task_panel.show_node(task_.get());
        alias_panel.show_node(alias_.get());
        struct Restore
        {
            Node& suite;
            Node& family;
            Node& task;
            ~Restore() {
                for (Node* n : {&suite, &family, &task}) {
                    if (n->get_persona()) {
                        n->deletePersona();
                    }
                }
                suite.addPersona(ecf::PersonaAttr::create("alice"));
                task.addPersona(ecf::PersonaAttr::create("bob"));
            }
        } restore{*suite_node_, *family_node_, *task_node_};
        task_node_->deletePersona();

        // Each change applied to the definitions, then notified to both panels, as by a synchronisation
        auto notify = [&](VNode* changed) {
            for (Panel* panel : {&task_panel, &alias_panel}) {
                panel->mark();
                panel->notifyBeginNodeChange(changed, persona, VNodeChange{});
            }
        };
        auto shows = [](const Panel& panel, const char* line) { return panel.text().contains(line); };

        family_node_->addPersona(ecf::PersonaAttr::create("carol")); // created on the family
        notify(family_.get());
        QVERIFY(shows(task_panel, "persona : carol (from /s/f)\n"));
        QVERIFY(shows(alias_panel, "persona : carol (from /s/f)\n"));

        family_node_->changePersona(ecf::PersonaAttr::create("dave")); // changed
        notify(family_.get());
        QVERIFY(shows(task_panel, "persona : dave (from /s/f)\n"));
        QVERIFY(shows(alias_panel, "persona : dave (from /s/f)\n"));

        suite_node_->changePersona(ecf::PersonaAttr::create("erin")); // overridden by the family: not reloaded
        notify(suite_.get());
        QVERIFY(!task_panel.reloaded());
        QVERIFY(!alias_panel.reloaded());

        family_node_->deletePersona(); // removed: the suite's is in effect again
        notify(family_.get());
        QVERIFY(shows(task_panel, "persona : erin (from /s)\n"));
        QVERIFY(shows(alias_panel, "persona : erin (from /s)\n"));

        task_node_->addPersona(ecf::PersonaAttr::create("frank")); // the task's own, for the task and its alias
        notify(task_.get());
        QVERIFY(shows(task_panel, "persona : frank (from /s/f/t)\n"));
        QVERIFY(shows(alias_panel, "persona : frank (from /s/f/t)\n"));

        suite_node_->deletePersona(); // then none on the path but the task's: unchanged, not reloaded
        notify(suite_.get());
        QVERIFY(!task_panel.reloaded());
        QVERIFY(!alias_panel.reloaded());
    }

    void the_panel_of_a_descendant_follows_the_personas_of_its_ancestors() {
        const std::vector<ecf::Aspect::Type> persona{ecf::Aspect::PERSONA};
        const std::vector<ecf::Aspect::Type> label{ecf::Aspect::LABEL};
        auto reloads = [](VNode* shown, VNode* changed, const std::vector<ecf::Aspect::Type>& aspects) {
            return OverviewItemWidget::reloads(shown, changed, aspects);
        };

        // The node itself: any change but of order
        QVERIFY(reloads(family_.get(), family_.get(), label));
        QVERIFY(!reloads(family_.get(), family_.get(), {ecf::Aspect::ORDER}));

        // An ancestor: only a change of its Persona, when it is the one in effect (/s for /s/f)
        QVERIFY(reloads(family_.get(), suite_.get(), persona));
        QVERIFY(!reloads(family_.get(), suite_.get(), label));

        // The Personas of the fixture restored at the end, whatever the outcome, for the other cases
        struct Restore
        {
            Node& suite;
            Node& family;
            Node& task;
            ~Restore() {
                for (Node* n : {&suite, &family, &task}) {
                    if (n->get_persona()) {
                        n->deletePersona();
                    }
                }
                suite.addPersona(ecf::PersonaAttr::create("alice"));
                task.addPersona(ecf::PersonaAttr::create("bob"));
            }
        } restore{*suite_node_, *family_node_, *task_node_};

        // Created on the family, changed on the suite, removed from the family: as the definitions are when notified
        family_node_->addPersona(ecf::PersonaAttr::create("charlie"));
        QVERIFY(reloads(task_.get(), family_.get(), persona) == false); // the task overrides it
        task_node_->deletePersona();
        QVERIFY(reloads(task_.get(), family_.get(), persona)); // now in effect for the task
        suite_node_->changePersona(ecf::PersonaAttr::create("dave"));
        QVERIFY(!reloads(task_.get(), suite_.get(), persona)); // the family is closer
        QVERIFY(!reloads(alias_.get(), suite_.get(), persona));
        family_node_->deletePersona();
        QVERIFY(reloads(task_.get(), family_.get(), persona)); // back to the suite
        QVERIFY(reloads(alias_.get(), family_.get(), persona));

        // An alias follows its task, overridden or not
        task_node_->addPersona(ecf::PersonaAttr::create("bob"));
        QVERIFY(reloads(alias_.get(), task_.get(), persona));
        QVERIFY(!reloads(alias_.get(), suite_.get(), persona));
        QVERIFY(!reloads(task_.get(), suite_.get(), persona));
    }

    void the_commands_name_the_node_and_the_persona() {
        QCOMPARE(VPersonaAttr::command("create", "alice"),
                 (std::vector<std::string>{"ecflow_client", "--persona=create", "<full_name>", "alice"}));
        QCOMPARE(VPersonaAttr::command("update", "bob"),
                 (std::vector<std::string>{"ecflow_client", "--persona=update", "<full_name>", "bob"}));
        QCOMPARE(VPersonaAttr::command("remove", ""),
                 (std::vector<std::string>{"ecflow_client", "--persona=remove", "<full_name>"}));
    }

    void a_persona_is_created_only_for_a_valid_name_on_a_node_still_there() {
        std::string error;
        auto create = [&error](VNode* target, bool accepted, const QString& answer) {
            error.clear();
            return VPersonaAttr::creation(target, accepted, answer, error);
        };
        const std::vector<std::string> alice{"ecflow_client", "--persona=create", "<full_name>", "alice"};

        QCOMPARE(create(family_.get(), true, "alice"), alice);
        QCOMPARE(create(family_.get(), true, "  alice "), alice); // trimmed
        QVERIFY(error.empty());

        QVERIFY(create(family_.get(), false, "alice").empty()); // cancelled
        QVERIFY(error.empty());
        for (const char* invalid : {"", "al ice", "alice:ops", "1234", "-alice"}) {
            QVERIFY(create(family_.get(), true, invalid).empty());
            QVERIFY(error.find("Invalid Persona") != std::string::npos);
            QVERIFY(error.find("1 to 32") != std::string::npos); // the rule, as every interface reports it
        }
        // The node removed by a synchronisation while the dialog was open
        QVERIFY(create(nullptr, true, "alice").empty());
        QVERIFY(error.find("no longer") != std::string::npos);
    }

    void the_editor_updates_a_changed_valid_persona() {
        auto* attribute = persona_of(task_.get());
        QVERIFY(attribute != nullptr);
        Editor editor(std::make_shared<Selection>(task_.get(), attribute));
        auto* value   = editor.findChild<QLineEdit*>();
        auto* buttons = editor.findChild<QDialogButtonBox*>();
        QVERIFY(value != nullptr && buttons != nullptr);
        auto* save  = buttons->button(QDialogButtonBox::Save);
        auto* reset = buttons->button(QDialogButtonBox::Reset);
        QVERIFY(save != nullptr && reset != nullptr);

        // Opened on the Persona of the node, nothing to save
        QCOMPARE(value->text(), QString("bob"));
        QVERIFY(!save->isEnabled());
        QVERIFY(!reset->isEnabled());

        // A changed valid name can be saved, as an update of the node; an invalid or unchanged one cannot
        value->setText(" carol ");
        QVERIFY(save->isEnabled());
        QVERIFY(reset->isEnabled());
        QCOMPARE(editor.updateCommand(),
                 (std::vector<std::string>{"ecflow_client", "--persona=update", "<full_name>", "carol"}));
        value->setText("ca rol");
        QVERIFY(!save->isEnabled());
        value->setText("bob");
        QVERIFY(!save->isEnabled());

        // Reset restores the Persona of the node
        value->setText("carol");
        reset->click();
        QCOMPARE(value->text(), QString("bob"));
        QVERIFY(!save->isEnabled());
        QVERIFY(editor.sent.empty());

        // Save sends the update of the node, once
        value->setText(" carol ");
        save->click();
        QCOMPARE(
            editor.sent,
            (std::vector<std::vector<std::string>>{{"ecflow_client", "--persona=update", "<full_name>", "carol"}}));
    }

    void the_editor_saves_a_changed_valid_persona_only() {
        QVERIFY(PersonaEditor::saveable("alice", "bob"));
        QVERIFY(PersonaEditor::saveable("alice", " bob "));
        QVERIFY(!PersonaEditor::saveable("alice", "alice"));
        QVERIFY(!PersonaEditor::saveable("alice", " alice "));
        QVERIFY(!PersonaEditor::saveable("alice", ""));
        QVERIFY(!PersonaEditor::saveable("alice", "<n/a>"));
        QVERIFY(!PersonaEditor::saveable("alice", "bob:ops"));
        QVERIFY(!PersonaEditor::saveable("alice", "b ob"));
        QVERIFY(!PersonaEditor::saveable("alice", "1234"));
    }

    void the_menus_offer_the_persona_operations() {
        QVERIFY(load_menus_once());
        auto find = [](const std::string& menu, const std::string& name, const std::string& command) -> MenuItem* {
            if (Menu* m = MenuHandler::findMenu(menu); m) {
                for (auto* item : m->itemsFixed()) {
                    if (item->name() == name && item->command().find(command) != std::string::npos) {
                        return item;
                    }
                }
            }
            return nullptr;
        };
        // Whether the item is offered, and enabled, for the given item (as for a selection of one)
        auto offered = [](MenuItem* item, VItem* on) {
            return item->visibleCondition()->execute(on) && item->enabledCondition()->execute(on);
        };

        // Create: on a suite, family or task without a Persona of its own, one node at a time
        MenuItem* add = find("Special", "Add persona ...", "add_persona");
        QVERIFY(add != nullptr);
        QVERIFY(offered(add, family_.get()));
        QVERIFY(!offered(add, suite_.get()));
        QVERIFY(!offered(add, alias_.get()));
        QVERIFY(!add->multiSelect());

        // Update (Edit ...) and Remove: on the Persona attribute
        VAttribute* attribute = persona_of(task_.get());
        QVERIFY(attribute != nullptr);
        bool editable = false;
        if (Menu* node = MenuHandler::findMenu("Node"); node) {
            for (auto* item : node->itemsFixed()) {
                editable = editable || (item->name() == "Edit ..." && offered(item, attribute));
            }
        }
        QVERIFY(editable);
        MenuItem* remove = find("Node", "Remove", "--persona=remove");
        QVERIFY(remove != nullptr && offered(remove, attribute));
        QCOMPARE(QString::fromStdString(remove->command()), QString("ecflow_client --persona=remove <parent_name>"));
        QVERIFY(!offered(remove, task_.get()));
        QVERIFY(!remove->multiSelect());
    }

    void cleanupTestCase() {
        // Children first, then the server, then the definitions they refer to
        alias_.reset();
        task_.reset();
        family_.reset();
        suite_.reset();
        server_.reset();
        defs_.reset();
    }
};

int run_test_persona(int argc, char** argv) {
    TestPersona test;
    return QTest::qExec(&test, argc, argv);
}

const QMetaObject* meta_test_persona() {
    return &TestPersona::staticMetaObject;
}

#include "TestPersona.moc"
