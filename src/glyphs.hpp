// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <QColor>
#include <QIcon>
#include <QRectF>

class QPainter;

enum class Glyph {
	Eye, EyeOff, Play, Pause, Stop, Skip, Filter, FilterOff, Speaker, SpeakerOff, Volume, Clock, GoTo,
	Plus, Pencil, Trash, Up, Down, Restart, Left, Right, With, After
};

/* Line icons, drawn so that they follow the theme and any DPI */
void PaintGlyph(QPainter &p, Glyph g, const QRectF &rect, const QColor &color);
QIcon GlyphIcon(Glyph g, const QColor &color, int size);

Glyph GlyphOf(const playout::Action &a);
Glyph GlyphOf(playout::ActionType type);
/* One colour for each type of action, readable on light and dark themes */
QColor ColorOf(playout::ActionType type, bool dark);
