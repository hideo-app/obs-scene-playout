// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <QString>

QString T(const char *key);
/* Name of the target, and what happens to it. `missing` = it does not exist any more */
struct ActionLabel {
	QString target;
	QString what;
	bool missing = false;
};
ActionLabel Label(const std::string &scene, const playout::Action &a);
QString SecondsText(int ms);
/* The two together: "Show \"Title\"" */
QString Describe(const std::string &scene, const playout::Action &a);
/* Name of the type of action, for menus and window titles */
QString TypeName(playout::ActionType type);
QString MediaOpName(playout::MediaOp op);
