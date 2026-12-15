// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "VariableEditor.hpp"

#include <QSettings>

#include "AttributeEditorFactory.hpp"
#include "CommandHandler.hpp"
#include "SessionHandler.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "VGenVarAttr.hpp"
#include "VNode.hpp"

namespace {

///
/// @brief Tests whether the current attribute may be edited, including Persona changes while a dialog is open.
///
/// @param[in] info The selection from which the editor was opened.
/// @param[in] name The variable name.
/// @return True when the attribute no longer exists or is read-only.
///
bool variable_read_only(VInfo& info, const std::string& name) {
    const auto* attribute = info.attribute();
    return !attribute ||
           VGenVarAttr::isReadOnly(name, attribute->type()->name() == "genvar" && info.node()->hasGeneratedPersona());
}

} // namespace

VariableEditorWidget::VariableEditorWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi(this);

    QLayoutItem* item = nullptr;
    item              = grid_->itemAtPosition(1, 0);
    Q_ASSERT(item);
    item->setAlignment(Qt::AlignLeft | Qt::AlignTop);
}

VariableEditor::VariableEditor(VInfo_ptr info, QWidget* parent)
    : AttributeEditor(info, "variable", parent),
      readOnly_(false) {
    w_ = new VariableEditorWidget(this);
    addForm(w_);

    VAttribute* a = info_->attribute();

    Q_ASSERT(a);
    Q_ASSERT(a->type());
    Q_ASSERT(a->type()->name() == "var" || a->type()->name() == "genvar");

    // One reading of the data: a synchronisation can change them between two readings
    const QStringList d = a->data();
    if (d.count() < 2) {
        return;
    }

    QString name = d.at(1);
    QString val;
    if (d.count() > 2) {
        val = d.at(2);
    }

    oriVal_ = val;

    w_->nameLabel_->setText(name);
    w_->valueTe_->setPlainText(val);
    w_->valueTe_->setFocus();

    QString typeLabel = (a->type()->name() == "var") ? "User variable" : "Generated variable";
    readOnly_         = variable_read_only(*info_, name.toStdString());
    if (readOnly_) {
        w_->valueTe_->setReadOnly(true);
        typeLabel += " (read only)";
    }
    else {
        connect(w_->valueTe_, SIGNAL(textChanged()), this, SLOT(slotValueChanged()));
    }

    header_->setInfo(QString::fromStdString(info_->path()), typeLabel);

    checkButtonStatus();

    readSettings();
}

VariableEditor::~VariableEditor() {
    writeSettings();
}

void VariableEditor::apply() {
    if (!readOnly_) {
        std::string val  = w_->valueTe_->toPlainText().toStdString();
        std::string name = w_->nameLabel_->text().toStdString();

        if (val != oriVal_.toStdString() && !variable_read_only(*info_, name)) {
            std::vector<std::string> cmd;
            VAttribute::buildAlterCommand(cmd, "change", "variable", name, val);
            CommandHandler::run(info_, cmd);
        }
    }
}

void VariableEditor::resetValue() {
    w_->valueTe_->setPlainText(oriVal_);
    checkButtonStatus();
}

void VariableEditor::slotValueChanged() {
    checkButtonStatus();
}

bool VariableEditor::isValueChanged() {
    return (oriVal_ != w_->valueTe_->toPlainText());
}

void VariableEditor::writeSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("VariableEditor")), QSettings::NativeFormat);

    // We have to clear it so that should not remember all the previous values
    settings.clear();

    settings.beginGroup("main");
    settings.setValue("size", size());
    settings.endGroup();
}

void VariableEditor::readSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("VariableEditor")), QSettings::NativeFormat);

    settings.beginGroup("main");
    if (settings.contains("size")) {
        resize(settings.value("size").toSize());
    }
    else {
        resize(QSize(310, 200));
    }

    settings.endGroup();
}

static AttributeEditorMaker<VariableEditor> makerStrVar("var");
static AttributeEditorMaker<VariableEditor> makerStrGenvar("genvar");
