// SPDX-FileCopyrightText: 2009- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0

#include "OverviewItemWidget.hpp"

#include <algorithm>

#include <QScrollBar>

#include "Highlighter.hpp"
#include "OverviewProvider.hpp"
#include "VConfig.hpp"
#include "VNode.hpp"
#include "VPersonaAttr.hpp"
#include "VReply.hpp"

//========================================================
//
// InfoItemWidget
//
//========================================================

OverviewItemWidget::OverviewItemWidget(QWidget* parent)
    : CodeItemWidget(parent) {
    fileLabel_->hide();
    externalTb_->hide();
    copyPathTb_->hide();
    messageLabel_->setShowTypeTitle(false);

    textEdit_->setShowLineNumbers(false);

    // The document becomes the owner of the highlighter
    new Highlighter(textEdit_->document(), "info");

    infoProvider_ = new OverviewProvider(this);

    // The effective Persona shown can come from an ancestor
    useAncestors_ = true;

    // Editor font
    // (loaded at start-up; absent only where the configuration is not, as in the tests of ecFlowUI)
    if (VProperty* font = VConfig::instance()->find("panel.overview.font"); font) {
        textEdit_->setFontProperty(font);
    }
}

OverviewItemWidget::~OverviewItemWidget() = default;

QWidget* OverviewItemWidget::realWidget() {
    return this;
}

void OverviewItemWidget::reload(VInfo_ptr info) {
    assert(active_);

    if (suspended_) {
        return;
    }

    clearContents();

    // set the info
    adjust(info);

    // Info must be a node
    if (info_) {
        reloadTb_->setEnabled(false);
        infoProvider_->info(info_);
    }
}

void OverviewItemWidget::reload() {
    // Save the vertical scrollbar pos
    lastScrollPos_ = textEdit_->verticalScrollBar()->value();

    textEdit_->clear();
    reloadTb_->setEnabled(false);
    infoProvider_->info(info_);
}

void OverviewItemWidget::clearContents() {
    InfoPanelItem::clear();
    textEdit_->clear();
    reloadTb_->setEnabled(true);
}

void OverviewItemWidget::infoReady(VReply* reply) {
    Q_ASSERT(reply);
    QString s = QString::fromStdString(reply->text());
    textEdit_->setPlainText(s);

    // Restore the vertical scrollbar pos
    textEdit_->verticalScrollBar()->setValue(lastScrollPos_);

    reloadTb_->setEnabled(true);
}

void OverviewItemWidget::infoProgress(VReply* reply) {
    QString s = QString::fromStdString(reply->text());
    textEdit_->setPlainText(s);
}

void OverviewItemWidget::infoFailed(VReply* reply) {
    QString s = QString::fromStdString(reply->errorText());
    textEdit_->setPlainText(s);

    reloadTb_->setEnabled(true);
}

bool OverviewItemWidget::reloads(const VNode* shown,
                                 const VNode* changed,
                                 const std::vector<ecf::Aspect::Type>& aspect) {
    if (!shown || !changed) {
        return false;
    }
    if (shown == changed) {
        return std::any_of(aspect.begin(), aspect.end(), [](auto it) {
            return it != ecf::Aspect::ORDER && it != ecf::Aspect::NOT_DEFINED;
        });
    }
    // Of an ancestor, only a change of its Persona can change what is shown, and only when it is the one in effect
    const bool persona = std::find(aspect.begin(), aspect.end(), ecf::Aspect::PERSONA) != aspect.end();
    return persona && shown->node() && changed->node() &&
           VPersonaAttr::affects_effective_persona(*shown->node(), *changed->node());
}

// At this point we can be sure that the node, or one of its ancestors, is handled by this item.
void OverviewItemWidget::nodeChanged(const VNode* node, const std::vector<ecf::Aspect::Type>& aspect) {
    if (frozen_) {
        return;
    }

    if (info_ && reloads(info_->node(), node, aspect)) {
        reload();
        return;
    }
}

void OverviewItemWidget::defsChanged(const std::vector<ecf::Aspect::Type>& aspect) {
    if (frozen_) {
        return;
    }

    for (auto it : aspect) {
        if (it == ecf::Aspect::SERVER_STATE || it == ecf::Aspect::SERVER_VARIABLE ||
            it == ecf::Aspect::ADD_REMOVE_ATTR) {
            reload();
            return;
        }
    }
}

void OverviewItemWidget::connectStateChanged() {
    if (frozen_) {
        return;
    }

    reload();
}

void OverviewItemWidget::reloadRequested() {
    reload();
}

void OverviewItemWidget::updateState(const FlagSet<ChangeFlag>& flags) {
    if (flags.isSet(SuspendedChanged)) {
        // Suspend
        if (suspended_) {
            reloadTb_->setEnabled(false);
        }
        // Resume
        else {
            if (info_ && info_->node()) {
                reloadTb_->setEnabled(true);
            }
            else {
                clearContents();
            }
        }
    }
}

static InfoPanelItemMaker<OverviewItemWidget> maker1("overview");
