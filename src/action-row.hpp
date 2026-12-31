// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include <QStyledItemDelegate>

/* Data of a row, for the delegate. Qt::UserRole is the id of the action. */
enum RowRole {
	RowTitle = Qt::UserRole + 10,
	RowDetail,
	RowGlyph,
	RowColor,
	RowTrigger, /* playout::Trigger */
	RowStep,    /* number of the step it belongs to */
	RowLast,    /* last action of its step */
	RowState,   /* RowStateValue */
	RowMissing,
};
enum RowStateValue { StatePlain, StateDone, StateCurrent, StateNext };

bool IsDark(const QPalette &palette);
/* Text that can be read on `background` */
QColor TextOn(const QColor &background);
QColor Mix(const QColor &a, const QColor &b, double amount);

/* Step number, icon, target and what happens to it */
class ActionRowDelegate : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;
	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};
