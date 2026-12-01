// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <string>
#include <vector>

#include <QString>

#include "AttributeEditor.hpp"
#include "VInfo.hpp"

class QLineEdit;

///
/// @brief The editor of the Persona of a node, which updates it through --persona.
///
class PersonaEditor : public AttributeEditor {
    Q_OBJECT
public:
    ///
    /// @brief Opens the editor on the Persona of a node.
    ///
    /// @param[in] info The selection: a Persona attribute.
    /// @param[in] parent The parent widget.
    ///
    explicit PersonaEditor(VInfo_ptr info, QWidget* parent = nullptr);

    ///
    /// @brief Returns the command that saving would run: the update of the node to the value typed, trimmed.
    ///
    /// @return The command, with the placeholder of the path of the node.
    ///
    std::vector<std::string> updateCommand() const;

    ///
    /// @brief Tells whether a value typed in the editor can be saved.
    ///
    /// @param[in] original The Persona shown when the editor opened.
    /// @param[in] value The value typed, compared once trimmed.
    /// @return true when the value differs from the original and is a valid Persona.
    ///
    static bool saveable(const QString& original, const QString& value);

public Q_SLOTS:
    ///
    /// @brief Saves the value typed, when saveable(); otherwise tells the user why not, and keeps the editor open.
    ///
    void accept() override;

protected Q_SLOTS:
    ///
    /// @brief Updates the buttons on a change of the value typed.
    ///
    void slotValueChanged();

protected:
    ///
    /// @brief Sends updateCommand() (through dispatch()).
    ///
    void apply() override;

    ///
    /// @brief Sends a command for the node of the editor to its server.
    ///
    /// @param[in] command The command, with the placeholder of the path of the node.
    ///
    virtual void dispatch(const std::vector<std::string>& command);

    ///
    /// @brief Restores the Persona shown when the editor opened.
    ///
    void resetValue() override;

    ///
    /// @brief Tells whether the value typed differs from the Persona shown when the editor opened.
    ///
    /// @return true when it differs, untrimmed.
    ///
    bool isValueChanged() override;

private:
    void updateButtons();

    QLineEdit* valueLe_{nullptr};
    QString oriVal_;
};
