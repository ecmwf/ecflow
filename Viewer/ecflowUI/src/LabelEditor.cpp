// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "LabelEditor.hpp"

#include <QSettings>

#include "AttributeEditorFactory.hpp"
#include "CommandHandler.hpp"
#include "SessionHandler.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"

LabelEditorWidget::LabelEditorWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi(this);

    QLayoutItem* item = nullptr;
    item              = grid_->itemAtPosition(1, 0);
    Q_ASSERT(item);
    item->setAlignment(Qt::AlignLeft | Qt::AlignTop);
}

LabelEditor::LabelEditor(VInfo_ptr info, QWidget* parent)
    : AttributeEditor(info, "label", parent) {
    w_ = new LabelEditorWidget(this);
    addForm(w_);

    VAttribute* a = info_->attribute();

    Q_ASSERT(a);
    Q_ASSERT(a->type());
    Q_ASSERT(a->type()->name() == "label");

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

    header_->setInfo(QString::fromStdString(info_->path()), "Label");

    connect(w_->valueTe_, SIGNAL(textChanged()), this, SLOT(slotValueChanged()));

    checkButtonStatus();

    readSettings();
}

LabelEditor::~LabelEditor() {
    writeSettings();
}

void LabelEditor::apply() {
    std::string val  = w_->valueTe_->toPlainText().toStdString();
    std::string name = w_->nameLabel_->text().toStdString();

    std::vector<std::string> cmd;
    VAttribute::buildAlterCommand(cmd, "change", "label", name, val);
    CommandHandler::run(info_, cmd);
}

void LabelEditor::resetValue() {
    w_->valueTe_->setPlainText(oriVal_);
    checkButtonStatus();
}

void LabelEditor::slotValueChanged() {
    checkButtonStatus();
}

bool LabelEditor::isValueChanged() {
    return (oriVal_ != w_->valueTe_->toPlainText());
}

void LabelEditor::writeSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("LabelEditor")), QSettings::NativeFormat);

    // We have to clear it so that should not remember all the previous values
    settings.clear();

    settings.beginGroup("main");
    settings.setValue("size", size());
    settings.endGroup();
}

void LabelEditor::readSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("LabelEditor")), QSettings::NativeFormat);

    settings.beginGroup("main");
    if (settings.contains("size")) {
        resize(settings.value("size").toSize());
    }
    else {
        resize(QSize(310, 200));
    }

    settings.endGroup();
}

static AttributeEditorMaker<LabelEditor> makerStr("label");
