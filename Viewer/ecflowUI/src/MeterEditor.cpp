// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "MeterEditor.hpp"

#include <QDebug>
#include <QSettings>

#include "AttributeEditorFactory.hpp"
#include "CommandHandler.hpp"
#include "SessionHandler.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"

MeterEditorWidget::MeterEditorWidget(QWidget* parent)
    : QWidget(parent) {
    setupUi(this);
}

MeterEditor::MeterEditor(VInfo_ptr info, QWidget* parent)
    : AttributeEditor(info, "meter", parent),
      oriVal_(0) {
    w_ = new MeterEditorWidget(this);
    addForm(w_);

    VAttribute* a = info_->attribute();

    Q_ASSERT(a);
    Q_ASSERT(a->type());
    Q_ASSERT(a->type()->name() == "meter");

    // One reading of the data: a synchronisation can change them between two readings
    const QStringList d = a->data();
    if (d.count() < 6) {
        return;
    }

    oriVal_ = d.at(2).toInt();
    int min = d.at(3).toInt();
    int max = d.at(4).toInt();

    if (min > max || oriVal_ < min || oriVal_ > max) {
        return;
    }

    w_->nameLabel_->setText(d.at(1));
    w_->valueSpin_->setRange(min, max);
    w_->valueSpin_->setValue(oriVal_);

    w_->minLabel_->setText(d.at(3));
    w_->maxLabel_->setText(d.at(4));
    w_->thresholdLabel_->setText(d.at(5));

    w_->valueSpin_->setFocus();

    header_->setInfo(QString::fromStdString(info_->path()), "Meter");

    connect(w_->valueSpin_, SIGNAL(valueChanged(int)), this, SLOT(slotValueChanged(int)));

    checkButtonStatus();

    readSettings();
}

MeterEditor::~MeterEditor() {
    writeSettings();
}

void MeterEditor::apply() {
    std::string val  = QString::number(w_->valueSpin_->value()).toStdString();
    std::string name = w_->nameLabel_->text().toStdString();

    std::vector<std::string> cmd;
    VAttribute::buildAlterCommand(cmd, "change", "meter", name, val);
    CommandHandler::run(info_, cmd);
}

void MeterEditor::resetValue() {
    w_->valueSpin_->setValue(oriVal_);
    checkButtonStatus();
}

void MeterEditor::slotValueChanged(int) {
    checkButtonStatus();
}

bool MeterEditor::isValueChanged() {
    return (oriVal_ != w_->valueSpin_->value());
}

void MeterEditor::writeSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("MeterEditor")), QSettings::NativeFormat);

    // We have to clear it so that should not remember all the previous values
    settings.clear();

    settings.beginGroup("main");
    settings.setValue("size", size());
    settings.endGroup();
}

void MeterEditor::readSettings() {
    SessionItem* cs = SessionHandler::instance()->current();
    Q_ASSERT(cs);
    QSettings settings(QString::fromStdString(cs->qtSettingsFile("MeterEditor")), QSettings::NativeFormat);

    settings.beginGroup("main");
    if (settings.contains("size")) {
        resize(settings.value("size").toSize());
    }
    else {
        resize(QSize(310, 200));
    }

    settings.endGroup();
}

static AttributeEditorMaker<MeterEditor> makerStr("meter");
