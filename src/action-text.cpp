// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "action-text.hpp"
#include "obs-scene-utils.hpp"

#include <obs-module.h>

#include <QLocale>

using namespace playout;

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QString TypeName(ActionType type)
{
	static const char *keys[] = {"Type.Visibility", "Type.Media", "Type.Filter", "Type.Mute",
				     "Type.Volume",     "Type.Wait",  "Type.GoTo"};
	return T(keys[(int)type]);
}

QString MediaOpName(MediaOp op)
{
	static const char *keys[] = {"Media.None",  "Media.Restart", "Media.Resume",
				     "Media.Pause", "Media.Stop",    "Media.Next"};
	return T(keys[(int)op]);
}

QString SecondsText(int ms)
{
	return QLocale().toString(ms / 1000.0, 'g', 6) + " s";
}

ActionLabel Label(const std::string &sceneId, const Action &a)
{
	QString name = QString::fromStdString(a.name);
	bool ok = false;

	if (a.type == ActionType::Wait) {
		ok = true;
	} else if (a.type == ActionType::Visibility) {
		for (const ItemRef &r : ListItems(SourceByUuid(sceneId)))
			if (r.id == a.itemId && r.groupId == a.groupId) {
				name = QString::fromStdString(r.name);
				ok = true;
			}
	} else {
		const OBSSource s = SourceByUuid(a.type == ActionType::GoTo ? a.scene : a.source);
		if (s && !obs_source_removed(s)) {
			name = QString::fromUtf8(obs_source_get_name(s));
			ok = true;
		}
		if (a.type == ActionType::Filter) {
			const OBSSource f = FindFilter(s, a.filter, a.filterName);
			ok = f != nullptr;
			name += " / " + (f ? QString::fromUtf8(obs_source_get_name(f))
					   : QString::fromStdString(a.filterName));
		}
	}
	ActionLabel l{name, "", !ok};
	switch (a.type) {
	case ActionType::Visibility:
		l.what = T(a.on ? "Edit.Show" : "Edit.Hide");
		break;
	case ActionType::Media:
		l.what = MediaOpName(a.op);
		if (a.untilEnd && (a.op == MediaOp::Restart || a.op == MediaOp::Resume))
			l.what += " " + T("Text.UntilEnd");
		break;
	case ActionType::Filter:
		l.what = T(a.on ? "Text.FilterOn" : "Text.FilterOff");
		break;
	case ActionType::Mute:
		l.what = T(a.on ? "Edit.Mute" : "Edit.Unmute");
		break;
	case ActionType::Volume:
		l.what = T("Text.Volume")
				 .arg(a.db <= -100.0 ? QString::fromUtf8("−∞") : QLocale().toString(a.db, 'f', 1));
		break;
	case ActionType::Wait:
		l.target = T("Type.Wait");
		l.what = SecondsText(a.durationMs);
		break;
	case ActionType::GoTo:
		l.what = T("Type.GoTo");
		break;
	}
	return l;
}

QString Describe(const std::string &scene, const Action &a)
{
	const ActionLabel l = Label(scene, a);
	return a.type == ActionType::Wait ? l.target + " " + l.what : l.what + ": " + l.target;
}
