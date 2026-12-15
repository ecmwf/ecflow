// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "PersonaEditor.hpp"

#include <QFormLayout>
#include <QLineEdit>

#include "AttributeEditorFactory.hpp"
#include "CommandHandler.hpp"
#include "UserMessage.hpp"
#include "VAttribute.hpp"
#include "VAttributeType.hpp"
#include "VPersonaAttr.hpp"
#include "ecflow/attribute/PersonaAttr.hpp"

PersonaEditor::PersonaEditor(VInfo_ptr info, QWidget* parent)
    : AttributeEditor(info, "persona", parent) {
    auto* form   = new QWidget(this);
    auto* layout = new QFormLayout(form);
    layout->setContentsMargins(0, 0, 0, 0);
    valueLe_ = new QLineEdit(form);
    valueLe_->setPlaceholderText("the name of an account");
    valueLe_->setToolTip("The account under which a server enabling Personas runs the job, kill and status commands");
    layout->addRow("Persona:", valueLe_);
    addForm(form);

    VAttribute* a = info_->attribute();
    Q_ASSERT(a);
    Q_ASSERT(a->type());
    Q_ASSERT(a->type()->name() == "persona");

    // One reading of the data: a synchronisation can change them between two readings
    const QStringList d = a->data();
    if (d.count() < 2) {
        return;
    }

    oriVal_ = d.at(1);
    valueLe_->setText(oriVal_);
    valueLe_->setFocus();

    header_->setInfo(QString::fromStdString(info_->path()), "Persona");

    connect(valueLe_, SIGNAL(textChanged(QString)), this, SLOT(slotValueChanged()));

    updateButtons();
    resize(QSize(310, 120));
}

bool PersonaEditor::saveable(const QString& original, const QString& value) {
    const QString trimmed = value.trimmed();
    return trimmed != original && ecf::PersonaAttr::is_valid(trimmed.toStdString());
}

void PersonaEditor::accept() {
    if (!saveable(oriVal_, valueLe_->text())) {
        const std::string value = valueLe_->text().trimmed().toStdString();
        std::string reason      = "the Persona is unchanged";
        try {
            (void)ecf::PersonaAttr::create(value);
        }
        catch (const std::exception& e) {
            reason = e.what(); // the rule, as every interface reports it
        }
        UserMessage::message(UserMessage::ERROR, true, "The Persona cannot be saved: " + reason);
        updateButtons();
        return;
    }
    AttributeEditor::accept();
}

std::vector<std::string> PersonaEditor::updateCommand() const {
    return VPersonaAttr::command("update", valueLe_->text().trimmed().toStdString());
}

void PersonaEditor::apply() {
    dispatch(updateCommand());
}

void PersonaEditor::dispatch(const std::vector<std::string>& command) {
    CommandHandler::run(info_, command);
}

void PersonaEditor::resetValue() {
    valueLe_->setText(oriVal_);
    updateButtons();
}

void PersonaEditor::slotValueChanged() {
    updateButtons();
}

bool PersonaEditor::isValueChanged() {
    return valueLe_->text() != oriVal_;
}

void PersonaEditor::updateButtons() {
    checkButtonStatus();
    setSaveStatus(saveable(oriVal_, valueLe_->text()));
}

static AttributeEditorMaker<PersonaEditor> makerStr("persona");
