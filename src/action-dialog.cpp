// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "action-dialog.hpp"
#include "action-text.hpp"
#include "obs-scene-utils.hpp"

#include <obs-frontend-api.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace playout;

static QString Name(obs_source_t *s)
{
	return QString::fromUtf8(obs_source_get_name(s));
}

static QString Uuid(obs_source_t *s)
{
	return QString::fromUtf8(obs_source_get_uuid(s));
}

static bool HasFilters(obs_source_t *s)
{
	return obs_source_filter_count(s) > 0;
}

QDoubleSpinBox *ActionDialog::Seconds(int ms, double min)
{
	auto *box = new QDoubleSpinBox;
	box->setRange(min, 3600);
	box->setDecimals(2);
	box->setSingleStep(0.1);
	box->setSuffix(" s");
	box->setValue(ms / 1000.0);
	return box;
}

ActionDialog::ActionDialog(const std::string &scene_, const Action &action, QWidget *parent)
	: QDialog(parent), scene(scene_), a(action)
{
	setWindowTitle(TypeName(a.type));
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	setMinimumWidth(420);

	auto *form = new QFormLayout;
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	BuildTarget(form);

	trigger = new QComboBox;
	trigger->addItem(T("Trigger.Click"));
	trigger->addItem(T("Trigger.With"));
	trigger->addItem(T("Trigger.After"));
	trigger->setCurrentIndex((int)a.trigger);
	form->addRow(T("Edit.Trigger"), trigger);
	delay = Seconds(a.delayMs, 0);
	form->addRow(T("Edit.Delay"), delay);
	note = new QLineEdit(QString::fromStdString(a.note));
	note->setPlaceholderText(T("Edit.Note.Hint"));
	form->addRow(T("Edit.Note"), note);

	buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	const std::pair<QWidget *, const char *> names[] = {
		{target, "target"}, {filter, "filter"},     {on, "on"},       {op, "op"},
		{back, "back"},     {untilEnd, "untilEnd"}, {db, "db"},       {dbBefore, "dbBefore"},
		{delay, "delay"},   {duration, "duration"}, {trigger, "trigger"}, {transition, "transition"},
		{note, "note"}};
	for (const auto &n : names)
		if (n.first)
			n.first->setObjectName(n.second);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addStretch();
	layout->addWidget(buttons);
	Update();
}

void ActionDialog::BuildTarget(QFormLayout *form)
{
	if (a.type != ActionType::Wait) {
		target = new QComboBox;
		target->setMaxVisibleItems(20);
		FillSources();
		form->addRow(T(a.type == ActionType::GoTo ? "Edit.Scene" : "Edit.Source"), target);
		connect(target, &QComboBox::currentIndexChanged, this, [this]() {
			FillFilters();
			/* the volume of the source now is the natural "before" */
			const OBSSource s = SourceByUuid(target->currentData().toString().toStdString());
			if (dbBefore && s)
				dbBefore->setValue(std::max(-100.0, (double)obs_mul_to_db(obs_source_get_volume(s))));
			Update();
		});
	}

	auto choice = [&](const char *yes, const char *no) {
		on = new QComboBox;
		on->addItem(T(yes), true);
		on->addItem(T(no), false);
		on->setCurrentIndex(a.on ? 0 : 1);
		form->addRow(T("Edit.Action"), on);
	};
	auto decibel = [&](double value, const char *label) {
		auto *box = new QDoubleSpinBox;
		box->setRange(-100, 26);
		box->setDecimals(1);
		box->setSingleStep(1);
		box->setSuffix(" dB");
		box->setSpecialValueText("-inf dB");
		box->setValue(value);
		form->addRow(T(label), box);
		return box;
	};
	auto media = [&](std::initializer_list<MediaOp> ops, MediaOp value, const char *label) {
		auto *box = new QComboBox;
		for (MediaOp o : ops)
			box->addItem(MediaOpName(o), (int)o);
		box->setCurrentIndex(std::max(0, box->findData((int)value)));
		form->addRow(T(label), box);
		return box;
	};

	switch (a.type) {
	case ActionType::Visibility:
		choice("Edit.Show", "Edit.Hide");
		break;
	case ActionType::Filter:
		filter = new QComboBox;
		form->addRow(T("Edit.Filter"), filter);
		FillFilters();
		connect(filter, &QComboBox::currentIndexChanged, this, &ActionDialog::Update);
		choice("Edit.Enable", "Edit.Disable");
		break;
	case ActionType::Mute:
		choice("Edit.Mute", "Edit.Unmute");
		break;
	case ActionType::Media:
		op = media({MediaOp::Restart, MediaOp::Resume, MediaOp::Pause, MediaOp::Stop, MediaOp::Next}, a.op,
			   "Edit.Action");
		untilEnd = new QCheckBox(T("Edit.UntilEnd"));
		untilEnd->setChecked(a.untilEnd);
		form->addRow("", untilEnd);
		back = media({MediaOp::None, MediaOp::Stop, MediaOp::Pause, MediaOp::Resume, MediaOp::Restart}, a.back,
			     "Edit.Back");
		connect(op, &QComboBox::currentIndexChanged, this, [this]() {
			/* the usual opposite */
			const MediaOp o = (MediaOp)op->currentData().toInt();
			const MediaOp b = o == MediaOp::Restart || o == MediaOp::Resume ? MediaOp::Stop
					  : o == MediaOp::Pause                         ? MediaOp::Resume
											: MediaOp::None;
			back->setCurrentIndex(back->findData((int)b));
			Update();
		});
		break;
	case ActionType::Volume:
		db = decibel(a.db, "Edit.Volume");
		dbBefore = decibel(a.dbBefore, "Edit.VolumeBefore");
		dbBefore->setToolTip(T("Edit.VolumeBefore.Tip"));
		if (a.name.empty() && target->currentIndex() >= 0) {
			const OBSSource s = SourceByUuid(target->currentData().toString().toStdString());
			if (s)
				dbBefore->setValue(std::max(-100.0, (double)obs_mul_to_db(obs_source_get_volume(s))));
		}
		break;
	case ActionType::Wait:
		duration = Seconds(a.durationMs, 0);
		form->addRow(T("Edit.Duration"), duration);
		break;
	case ActionType::GoTo: {
		transition = new QComboBox;
		transition->addItem(T("Edit.CurrentTransition"), "");
		obs_frontend_source_list list = {};
		obs_frontend_get_transitions(&list);
		for (size_t i = 0; i < list.sources.num; i++)
			transition->addItem(Name(list.sources.array[i]), Name(list.sources.array[i]));
		obs_frontend_source_list_free(&list);
		const QString current = QString::fromStdString(a.transition);
		int i = transition->findData(current);
		if (i < 0) {
			transition->addItem(T("Edit.Missing").arg(current), current);
			i = transition->count() - 1;
		}
		transition->setCurrentIndex(i);
		form->addRow(T("Edit.Transition"), transition);
		duration = Seconds(a.transitionMs, 0.05);
		duration->setMaximum(20);
		form->addRow(T("Edit.Duration"), duration);
		connect(transition, &QComboBox::currentIndexChanged, this, &ActionDialog::Update);
		break;
	}
	}
}

void ActionDialog::FillSources()
{
	const OBSSource s = SourceByUuid(scene);

	if (a.type == ActionType::Visibility) {
		int selected = -1;
		for (const ItemRef &r : ListItems(s)) {
			QString text = QString::fromStdString(r.name);
			if (r.groupId)
				text = QString::fromStdString(r.group) + " / " + text;
			if (r.occurrence)
				text += QString(" (%1)").arg(r.occurrence + 1);
			target->addItem(text, QVariantList{(qlonglong)r.groupId, (qlonglong)r.id});
			target->setItemData(target->count() - 1, QString::fromStdString(r.name), Qt::UserRole + 1);
			if (a.itemId ? r.id == a.itemId && r.groupId == a.groupId
				     : selected < 0 && obs_sceneitem_selected(r.item))
				selected = target->count() - 1;
		}
		if (a.itemId && selected < 0) {
			target->insertItem(0, T("Edit.Missing").arg(QString::fromStdString(a.name)),
					   QVariantList{(qlonglong)a.groupId, (qlonglong)a.itemId});
			target->setItemData(0, QString::fromStdString(a.name), Qt::UserRole + 1);
		}
		target->setCurrentIndex(target->count() ? std::max(0, selected) : -1);
		return;
	}

	QSet<QString> seen;
	auto add = [&](obs_source_t *src) {
		const uint32_t flags = obs_source_get_output_flags(src);
		const bool fits = a.type == ActionType::GoTo     ? true
				  : a.type == ActionType::Media  ? (flags & OBS_SOURCE_CONTROLLABLE_MEDIA) != 0
				  : a.type == ActionType::Filter ? HasFilters(src)
								 : (flags & OBS_SOURCE_AUDIO) != 0;
		if (!fits || seen.contains(Uuid(src)))
			return;
		seen.insert(Uuid(src));
		target->addItem(Name(src), Uuid(src));
	};

	if (a.type != ActionType::GoTo) {
		/* first what is in the scene, then everything else by name */
		add(s);
		for (const ItemRef &r : ListItems(s))
			add(obs_sceneitem_get_source(r.item));
		if (target->count())
			target->insertSeparator(target->count());
		std::vector<OBSSource> others;
		obs_enum_sources(
			[](void *p, obs_source_t *src) {
				((std::vector<OBSSource> *)p)->emplace_back(src);
				return true;
			},
			&others);
		if (a.type == ActionType::Filter)
			obs_enum_scenes(
				[](void *p, obs_source_t *src) {
					((std::vector<OBSSource> *)p)->emplace_back(src);
					return true;
				},
				&others);
		std::sort(others.begin(), others.end(), [](const OBSSource &x, const OBSSource &y) {
			return Name(x).localeAwareCompare(Name(y)) < 0;
		});
		const int before = target->count();
		for (const OBSSource &o : others)
			add(o);
		if (before && target->count() == before)
			target->removeItem(before - 1); /* nothing after the separator */
	} else {
		obs_frontend_source_list list = {};
		obs_frontend_get_scenes(&list);
		for (size_t i = 0; i < list.sources.num; i++)
			add(list.sources.array[i]);
		obs_frontend_source_list_free(&list);
	}

	const QString current = QString::fromStdString(a.type == ActionType::GoTo ? a.scene : a.source);
	int i = target->findData(current);
	if (i < 0 && !current.isEmpty()) {
		target->insertItem(0, T("Edit.Missing").arg(QString::fromStdString(a.name)), current);
		i = 0;
	}
	if (i < 0 && a.type == ActionType::GoTo) {
		/* the scene after this one */
		i = target->findData(QString::fromStdString(scene)) + 1;
		if (i >= target->count())
			i = 0;
	}
	target->setCurrentIndex(target->count() ? std::max(0, i) : -1);
}

void ActionDialog::FillFilters()
{
	if (!filter)
		return;
	const QSignalBlocker block(filter);
	filter->clear();
	const std::string id = target->currentData().toString().toStdString();
	const OBSSource s = SourceByUuid(id);
	if (s)
		obs_source_enum_filters(
			s,
			[](obs_source_t *, obs_source_t *f, void *p) {
				((QComboBox *)p)->addItem(Name(f), Uuid(f));
			},
			filter);
	if (id == a.source) {
		const OBSSource f = FindFilter(s, a.filter, a.filterName);
		if (f) {
			filter->setCurrentIndex(filter->findData(Uuid(f)));
		} else if (!a.filterName.empty()) {
			filter->insertItem(0, T("Edit.Missing").arg(QString::fromStdString(a.filterName)),
					   QString::fromStdString(a.filter));
			filter->setCurrentIndex(0);
		}
	}
}

void ActionDialog::Update()
{
	if (untilEnd) {
		const MediaOp o = (MediaOp)op->currentData().toInt();
		untilEnd->setEnabled(o == MediaOp::Restart || o == MediaOp::Resume);
	}
	if (transition)
		duration->setEnabled(transition->currentIndex() > 0);
	if (buttons)
		buttons->button(QDialogButtonBox::Ok)
			->setEnabled((!target || target->currentIndex() >= 0) && (!filter || filter->currentIndex() >= 0));
}

Action ActionDialog::Result() const
{
	Action r = a;
	auto ms = [](const QDoubleSpinBox *box) { return (int)std::lround(box->value() * 1000); };

	r.trigger = (Trigger)trigger->currentIndex();
	r.delayMs = ms(delay);
	r.note = note->text().trimmed().toStdString();
	if (on)
		r.on = on->currentData().toBool();

	if (a.type == ActionType::Visibility) {
		const QVariantList ids = target->currentData().toList();
		r.groupId = ids.value(0).toLongLong();
		r.itemId = ids.value(1).toLongLong();
		r.name = target->currentData(Qt::UserRole + 1).toString().toStdString();
	} else if (target) {
		const std::string id = target->currentData().toString().toStdString();
		(a.type == ActionType::GoTo ? r.scene : r.source) = id;
		const OBSSource s = SourceByUuid(id);
		if (s)
			r.name = obs_source_get_name(s);
	}
	if (filter) {
		r.filter = filter->currentData().toString().toStdString();
		const OBSSource f = FindFilter(SourceByUuid(r.source), r.filter, "");
		if (f)
			r.filterName = obs_source_get_name(f);
	}
	if (op) {
		r.op = (MediaOp)op->currentData().toInt();
		r.back = (MediaOp)back->currentData().toInt();
		r.untilEnd = untilEnd->isChecked();
	}
	if (db) {
		r.db = db->value();
		r.dbBefore = dbBefore->value();
	}
	if (a.type == ActionType::Wait)
		r.durationMs = ms(duration);
	if (transition) {
		r.transition = transition->currentData().toString().toStdString();
		r.transitionMs = ms(duration);
	}
	return r;
}
