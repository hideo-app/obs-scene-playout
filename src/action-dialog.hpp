// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QFormLayout;
class QLineEdit;

/* Editor of one action. The type is fixed: it is chosen when adding. */
class ActionDialog : public QDialog {
public:
	ActionDialog(const std::string &scene, const playout::Action &action, QWidget *parent);
	playout::Action Result() const;

private:
	void BuildTarget(QFormLayout *form);
	void FillSources();
	void FillFilters();
	void Update();
	QDoubleSpinBox *Seconds(int ms, double min);

	std::string scene;
	playout::Action a;

	QComboBox *trigger = nullptr;
	QDoubleSpinBox *delay = nullptr;
	QLineEdit *note = nullptr;
	QComboBox *target = nullptr;
	QComboBox *filter = nullptr;
	QComboBox *on = nullptr;
	QComboBox *op = nullptr;
	QComboBox *back = nullptr;
	QCheckBox *untilEnd = nullptr;
	QDoubleSpinBox *db = nullptr;
	QDoubleSpinBox *dbBefore = nullptr;
	QDoubleSpinBox *duration = nullptr;
	QComboBox *transition = nullptr;
	QDialogButtonBox *buttons = nullptr;
};
