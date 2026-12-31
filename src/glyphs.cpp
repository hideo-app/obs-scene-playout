// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "glyphs.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

using namespace playout;

/* All the shapes are in a 24 x 24 box */
void PaintGlyph(QPainter &p, Glyph g, const QRectF &rect, const QColor &color)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.translate(rect.topLeft());
	p.scale(rect.width() / 24, rect.height() / 24);
	p.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);

	QPainterPath s;
	auto line = [&s](std::initializer_list<QPointF> points) {
		bool first = true;
		for (const QPointF &q : points) {
			first ? s.moveTo(q) : s.lineTo(q);
			first = false;
		}
	};
	auto eye = [&]() {
		s.moveTo(2, 12);
		s.cubicTo(6, 4, 18, 4, 22, 12);
		s.cubicTo(18, 20, 6, 20, 2, 12);
		s.addEllipse(QPointF(12, 12), 3, 3);
	};
	auto speaker = [&]() { line({{3, 9}, {7, 9}, {12, 5}, {12, 19}, {7, 15}, {3, 15}, {3, 9}}); };
	auto funnel = [&]() { line({{3, 4}, {21, 4}, {14, 12.5}, {14, 20}, {10, 18}, {10, 12.5}, {3, 4}}); };

	switch (g) {
	case Glyph::Eye:
		eye();
		break;
	case Glyph::EyeOff:
		eye();
		line({{4, 3}, {20, 21}});
		break;
	case Glyph::Play:
		p.setBrush(color);
		line({{7, 4}, {19, 12}, {7, 20}, {7, 4}});
		break;
	case Glyph::Pause:
		line({{8, 5}, {8, 19}});
		line({{16, 5}, {16, 19}});
		break;
	case Glyph::Stop:
		p.setBrush(color);
		s.addRoundedRect(QRectF(6, 6, 12, 12), 1, 1);
		break;
	case Glyph::Skip:
		line({{5, 5}, {15, 12}, {5, 19}, {5, 5}});
		line({{19, 5}, {19, 19}});
		break;
	case Glyph::Filter:
		funnel();
		break;
	case Glyph::FilterOff:
		funnel();
		line({{4, 21}, {21, 9}});
		break;
	case Glyph::Speaker:
		speaker();
		s.arcMoveTo(QRectF(10, 7, 10, 10), -50);
		s.arcTo(QRectF(10, 7, 10, 10), -50, 100);
		break;
	case Glyph::SpeakerOff:
		speaker();
		line({{16, 9}, {22, 15}});
		line({{22, 9}, {16, 15}});
		break;
	case Glyph::Volume:
		line({{6, 3}, {6, 21}});
		line({{12, 3}, {12, 21}});
		line({{18, 3}, {18, 21}});
		line({{3.5, 14}, {8.5, 14}});
		line({{9.5, 8}, {14.5, 8}});
		line({{15.5, 16}, {20.5, 16}});
		break;
	case Glyph::Clock:
		s.addEllipse(QPointF(12, 12), 9, 9);
		line({{12, 7}, {12, 12}, {15.5, 14}});
		break;
	case Glyph::GoTo:
		line({{12, 4}, {20, 4}, {20, 20}, {12, 20}});
		line({{3, 12}, {14, 12}});
		line({{10, 8}, {14, 12}, {10, 16}});
		break;
	case Glyph::Plus:
	case Glyph::With:
		line({{12, 5}, {12, 19}});
		line({{5, 12}, {19, 12}});
		break;
	case Glyph::Pencil:
		line({{4, 20}, {5, 15.5}, {16.5, 4}, {20, 7.5}, {8.5, 19}, {4, 20}});
		line({{14, 6.5}, {17.5, 10}});
		break;
	case Glyph::Trash:
		line({{4, 7}, {20, 7}});
		line({{9, 7}, {9, 4}, {15, 4}, {15, 7}});
		line({{6, 7}, {7, 20}, {17, 20}, {18, 7}});
		break;
	case Glyph::Up:
		line({{6, 14.5}, {12, 8.5}, {18, 14.5}});
		break;
	case Glyph::Down:
		line({{6, 9.5}, {12, 15.5}, {18, 9.5}});
		break;
	case Glyph::Restart:
		line({{6, 5}, {6, 19}});
		line({{19, 5}, {10, 12}, {19, 19}, {19, 5}});
		break;
	case Glyph::Left:
		line({{14.5, 5}, {7.5, 12}, {14.5, 19}});
		break;
	case Glyph::Right:
		line({{9.5, 5}, {16.5, 12}, {9.5, 19}});
		break;
	case Glyph::After:
		line({{12, 4}, {12, 19}});
		line({{6, 13}, {12, 19}, {18, 13}});
		break;
	}
	p.drawPath(s);
	p.restore();
}

QIcon GlyphIcon(Glyph g, const QColor &color, int size)
{
	QIcon icon;
	for (int scale : {1, 2, 3}) {
		for (QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled}) {
			QPixmap map(size * scale, size * scale);
			map.setDevicePixelRatio(scale);
			map.fill(Qt::transparent);
			QPainter p(&map);
			QColor c = color;
			if (mode == QIcon::Disabled)
				c.setAlphaF(0.3f);
			PaintGlyph(p, g, QRectF(0, 0, size, size), c);
			p.end();
			icon.addPixmap(map, mode);
		}
	}
	return icon;
}

Glyph GlyphOf(const Action &a)
{
	switch (a.type) {
	case ActionType::Visibility:
		return a.on ? Glyph::Eye : Glyph::EyeOff;
	case ActionType::Filter:
		return a.on ? Glyph::Filter : Glyph::FilterOff;
	case ActionType::Mute:
		return a.on ? Glyph::SpeakerOff : Glyph::Speaker;
	case ActionType::Media:
		return a.op == MediaOp::Pause  ? Glyph::Pause
		       : a.op == MediaOp::Stop ? Glyph::Stop
		       : a.op == MediaOp::Next ? Glyph::Skip
					       : Glyph::Play;
	default:
		return GlyphOf(a.type);
	}
}

Glyph GlyphOf(ActionType type)
{
	static const Glyph glyphs[] = {Glyph::Eye,    Glyph::Play,  Glyph::Filter, Glyph::SpeakerOff,
				       Glyph::Volume, Glyph::Clock, Glyph::GoTo};
	return glyphs[(int)type];
}

QColor ColorOf(ActionType type, bool dark)
{
	static const QRgb onDark[] = {0x6fb1ff, 0x5fd38a, 0xc39bff, 0xff9f6b, 0xff9f6b, 0xb4bccb, 0xffcf5c};
	static const QRgb onLight[] = {0x1f63c4, 0x1b7f45, 0x7440c4, 0xb8500f, 0xb8500f, 0x5a6373, 0x8f6400};
	return QColor(dark ? onDark[(int)type] : onLight[(int)type]);
}
