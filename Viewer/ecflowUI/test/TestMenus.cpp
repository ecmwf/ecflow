// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include <map>
#include <set>
#include <string>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QXmlStreamReader>
#include <QtTest>

#include "MenuHandler.hpp"
#include "TestMenuConfiguration.hpp"
#include "TestSuites.hpp"

///
/// @brief Checks that the entries of the menus of ecFlowUI follow one rule: an entry that opens a window, a panel or a
///        dialog of ecFlowUI ends with " ...", and no other entry ends with "...".
///
/// @details A confirmation box does not count, since it only asks whether to act; nor does the window of an external
///          application (a browser, a comparison tool) or the window showing the output of a command run at once.
///          An entry whose action is to create a tab, a window or a dashboard panel acts at once, since the creation is
///          the whole action. Every entry must be classified here, so that a new entry is classified when it is added.
///
class TestMenus : public QObject {
    Q_OBJECT

private:
    /// How an entry of a menu behaves when selected
    enum class Kind { Window, Immediate, Unknown };

    ///
    /// @brief Classifies an entry of the node menus by its command and handler.
    ///
    /// @param[in] item The entry.
    /// @return Whether the entry opens a window, acts at once, or is not classified.
    ///
    static Kind kind_of(const MenuItem& item) {
        static const std::set<std::string> window_handlers    = {"info_panel", "dashboard"};
        static const std::set<std::string> window_commands    = {"add_jira_label",
                                                                 "add_label",
                                                                 "add_permissions",
                                                                 "add_persona",
                                                                 "custom",
                                                                 "edit",
                                                                 "edit_server_permissions"};
        static const std::set<std::string> immediate_commands = {"", // a heading, such as "Recent"
                                                                 "NoCommand",
                                                                 "check_ui_node_state",
                                                                 "collapse",
                                                                 "copy",
                                                                 "create_jsd_ticket",
                                                                 "delete_permissions",
                                                                 "execute_aborted",
                                                                 "expand",
                                                                 "expand_parent",
                                                                 "filterOne",
                                                                 "lookup",
                                                                 "mark_for_move",
                                                                 "move_marked",
                                                                 "open_link_in_browser",
                                                                 "rerun_aborted",
                                                                 "toggle_expand",
                                                                 "unlock -y"};
        const auto& command                                   = item.command();
        if (window_handlers.count(item.handler()) != 0 || window_commands.count(command) != 0) {
            return Kind::Window;
        }
        if (immediate_commands.count(command) != 0 || command.rfind("ecflow_client ", 0) == 0 ||
            command.rfind("sh ", 0) == 0) {
            return Kind::Immediate;
        }
        return Kind::Unknown;
    }

    ///
    /// @brief Checks the label of an entry against its kind.
    ///
    /// @param[in] label The label of the entry, without its keyboard accelerator.
    /// @param[in] kind The kind of the entry.
    /// @param[in] what A description of the entry, for the failure message.
    /// @return True when the label follows the rule.
    ///
    static bool follows_the_rule(const QString& label, Kind kind, const QString& what) {
        if (kind == Kind::Unknown) {
            QTest::qFail(qPrintable("Not classified: " + what), __FILE__, __LINE__);
            return false;
        }
        if (label.endsWith(QChar(0x2026))) {
            QTest::qFail(qPrintable("Unexpected ellipsis character at the end of " + what), __FILE__, __LINE__);
            return false;
        }
        if (kind == Kind::Window && !(label.endsWith(" ...") && !label.endsWith("  ..."))) {
            QTest::qFail(qPrintable("Expected \" ...\" at the end of " + what), __FILE__, __LINE__);
            return false;
        }
        if (kind == Kind::Immediate && label.endsWith("...")) {
            QTest::qFail(qPrintable("Unexpected ellipsis at the end of " + what), __FILE__, __LINE__);
            return false;
        }
        return true;
    }

private Q_SLOTS:
    void every_node_menu_entry_follows_the_rule() {
        QVERIFY(load_menus_once());
        MenuHandler::refreshCustomMenuCommands(); // the entries built in code, under "User defined"

        QFile file(ECF_TEST_UI_MENUS);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto menus = QJsonDocument::fromJson(file.readAll()).object().value("menus").toArray();
        QVERIFY(!menus.isEmpty());

        int windows = 0;
        bool manage = false;
        for (const auto& value : menus) {
            const auto name = value.toObject().value("name").toString().toStdString();
            Menu* menu      = MenuHandler::findMenu(name);
            QVERIFY2(menu != nullptr, name.c_str());
            for (const auto* item : menu->itemsFixed()) {
                if (item->isDivider() || item->isSubMenu() || item->isCustom()) {
                    continue;
                }
                const auto label = QString::fromStdString(item->name());
                const auto kind  = kind_of(*item);
                const auto what  = "the entry \"" + label + "\" of the menu \"" + QString::fromStdString(name) +
                                  "\" (command \"" + QString::fromStdString(item->command()) + "\")";
                if (!follows_the_rule(label, kind, what)) {
                    return;
                }
                windows += kind == Kind::Window ? 1 : 0;
                manage = manage || (item->command() == "custom" && label == "Manage commands ...");
            }
        }
        QVERIFY(windows > 0);
        QVERIFY2(manage, "The entry \"Manage commands ...\" of the menu \"User defined\" was not found");
    }

    void every_main_window_menu_entry_follows_the_rule() {
        // The actions of the main window, by the name given to them in MainWindow.ui
        static const std::map<std::string, Kind> kinds = {{"actionAbout", Kind::Window},
                                                          {"actionAddInfoPanel", Kind::Immediate},
                                                          {"actionAddTableWidget", Kind::Immediate},
                                                          {"actionAddTreeWidget", Kind::Immediate},
                                                          {"actionClose", Kind::Immediate},
                                                          {"actionCommandOutput", Kind::Window},
                                                          {"actionManageServers", Kind::Window},
                                                          {"actionManageSessions", Kind::Window},
                                                          {"actionNewTab", Kind::Immediate},
                                                          {"actionNewWindow", Kind::Immediate},
                                                          {"actionNotification", Kind::Window},
                                                          {"actionPreferences", Kind::Window},
                                                          {"actionQuit", Kind::Immediate},
                                                          {"actionRefresh", Kind::Immediate},
                                                          {"actionRefreshSelected", Kind::Immediate},
                                                          {"actionReset", Kind::Immediate},
                                                          {"actionResetSelected", Kind::Immediate},
                                                          {"actionSaveSessionAs", Kind::Window},
                                                          {"actionSearch", Kind::Window},
                                                          {"actionShortcutHelp", Kind::Window}};

        QFile file(ECF_TEST_UI_MAIN_WINDOW);
        QVERIFY(file.open(QIODevice::ReadOnly));

        // The labels of the actions, and the actions placed in a menu
        std::map<std::string, QString> labels;
        std::set<std::string> in_menus;
        QXmlStreamReader xml(&file);
        std::string action;  // the action being read
        int menu_depth  = 0; // the depth of nested QMenu widgets
        bool text_label = false;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                const auto element = xml.name().toString();
                if (element == "widget") {
                    menu_depth += (menu_depth > 0 || xml.attributes().value("class") == QLatin1String("QMenu")) ? 1 : 0;
                }
                else if (element == "addaction" && menu_depth > 0) {
                    in_menus.insert(xml.attributes().value("name").toString().toStdString());
                }
                else if (element == "action") {
                    action = xml.attributes().value("name").toString().toStdString();
                }
                else if (element == "property") {
                    text_label = !action.empty() && xml.attributes().value("name") == QLatin1String("text");
                }
                else if (element == "string" && text_label) {
                    labels[action] = xml.readElementText().remove('&');
                    text_label     = false;
                }
            }
            else if (xml.isEndElement()) {
                const auto element = xml.name().toString();
                if (element == "widget" && menu_depth > 0) {
                    --menu_depth;
                }
                else if (element == "action") {
                    action.clear();
                }
            }
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        QVERIFY(!in_menus.empty());

        // Every action classified here is in a menu: a stale entry is removed
        for (const auto& [name, kind] : kinds) {
            QVERIFY2(in_menus.count(name) != 0,
                     qPrintable("Classified, but in no menu: " + QString::fromStdString(name)));
        }

        for (const auto& name : in_menus) {
            if (name == "separator") {
                continue;
            }
            const auto found = kinds.find(name);
            const auto kind  = found == kinds.end() ? Kind::Unknown : found->second;
            const auto what =
                "the entry \"" + labels[name] + "\" of the main window (" + QString::fromStdString(name) + ")";
            if (!follows_the_rule(labels[name], kind, what)) {
                return;
            }
        }
    }
};

int run_test_menus(int argc, char** argv) {
    TestMenus test;
    return QTest::qExec(&test, argc, argv);
}

const QMetaObject* meta_test_menus() {
    return &TestMenus::staticMetaObject;
}

#include "TestMenus.moc"
