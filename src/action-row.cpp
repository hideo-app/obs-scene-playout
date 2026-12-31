// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "action-row.hpp"
#include "glyphs.hpp"

#include <QPainter>
#include <QPalette>

using playout::Trigger;

bool IsDark(const QPalette &palette)
{
	return palette.color(QPalette::Text).lightness() > palette.color(QPalette::Base).lightness();
}

QColor Mix(const QColor &a, const QColor &b, double t)
{
	return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t),
				float(a.greenF() + (b.greenF() - a.greenF()) * t),
				float(a.blueF() + (b.blueF() - a.blueF()) * t));
}

QColor TextOn(const QColor &c)
{
	const double light = 0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF();
	return light > 0.55 ? QColor(0x13, 0x14, 0x1a) : QColor(Qt::white);
}

static QFont Small(QFont f)
{
	if (f.pixelSize() > 0)
		f.setPixelSize(qMax(9, f.pixelSize() * 85 / 100));
	else
		f.setPointSizeF(f.pointSizeF() * 0.85);
	return f;
}

QSize ActionRowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
	return {100, QFontMetrics(option.font).height() + QFontMetrics(Small(option.font)).height() + 14};
}

void ActionRowDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	p->save();
	p->setRenderHint(QPainter::Antialiasing);

	const QPalette &pal = option.palette;
	const QColor text = pal.color(QPalette::Active, QPalette::Text), base = pal.color(QPalette::Active, QPalette::Base),
		     accent = pal.color(QPalette::Active, QPalette::Highlight);
	const QColor muted = Mix(text, base, 0.42);
	const int state = index.data(RowState).toInt();
	const bool current = state == StateCurrent, done = state == StateDone;
	const bool missing = index.data(RowMissing).toBool();
	const bool selected = option.state & QStyle::State_Selected, hover = option.state & QStyle::State_MouseOver;
	const auto trigger = (Trigger)index.data(RowTrigger).toInt();
	const int step = index.data(RowStep).toInt();
	const bool first = trigger == Trigger::Click || index.row() == 0;
	const bool last = index.data(RowLast).toBool();

	/* the rows of a step make one block */
	const QRectF r = QRectF(option.rect).adjusted(2, first ? 1.5 : 0, -2, last ? -1.5 : 0);
	const double radius = 6;
	p->setClipRect(r);
	const QRectF block = r.adjusted(0, first ? 0 : -radius * 2, 0, last ? 0 : radius * 2);
	const QColor lift = Mix(base, text, 0.055);
	p->setPen(Qt::NoPen);
	p->setBrush(current ? Mix(base, accent, 0.38) : lift);
	p->drawRoundedRect(block, radius, radius);
	if (hover && !selected) {
		QColor c = text;
		c.setAlphaF(0.05f);
		p->fillRect(r, c);
	}
	if (current) {
		p->setBrush(Mix(accent, text, 0.25));
		p->drawRect(QRectF(r.left(), r.top(), 4, r.height()));
	}
	p->setClipping(false);
	if (selected) {
		p->setPen(QPen(Mix(accent, text, 0.35), 1.5));
		p->setBrush(Qt::NoBrush);
		p->drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), radius - 1, radius - 1);
	}

	/* the number of the step, or the link with the action before */
	const double cy = r.center().y();
	const QPointF mark(r.left() + 22, cy);
	if (trigger == Trigger::Click) {
		QFont f = option.font;
		f.setBold(true);
		p->setFont(f);
		const QString number = QString::number(step);
		const double w = qMax(22.0, QFontMetricsF(f).horizontalAdvance(number) + 10);
		const QRectF badge(mark.x() - w / 2, cy - 11, w, 22);
		p->setPen(state == StateNext ? QPen(Mix(accent, text, 0.3), 1.5) : QPen(Qt::NoPen));
		p->setBrush(current ? accent : Mix(base, text, done ? 0.08 : 0.16));
		p->drawRoundedRect(badge, 11, 11);
		p->setPen(current ? TextOn(accent) : done ? muted : text);
		p->drawText(badge, Qt::AlignCenter, number);
		if (!last) {
			p->setPen(QPen(Mix(base, text, 0.25), 1.5));
			p->drawLine(QPointF(mark.x(), cy + 13), QPointF(mark.x(), r.bottom()));
		}
	} else {
		p->setPen(QPen(Mix(base, text, 0.25), 1.5));
		if (index.row() > 0)
			p->drawLine(QPointF(mark.x(), r.top()), QPointF(mark.x(), cy - 8));
		if (!last)
			p->drawLine(QPointF(mark.x(), cy + 8), QPointF(mark.x(), r.bottom()));
		PaintGlyph(*p, trigger == Trigger::WithPrevious ? Glyph::With : Glyph::After,
			   QRectF(mark.x() - 6, cy - 6, 12, 12), muted);
	}

	QColor tint = index.data(RowColor).value<QColor>();
	const QColor error = IsDark(pal) ? QColor(0xff, 0x7b, 0x72) : QColor(0xc0, 0x1c, 0x37);
	if (missing)
		tint = error;
	else if (done)
		tint = Mix(tint, base, 0.45);
	const double left = r.left() + 44;
	PaintGlyph(*p, (Glyph)index.data(RowGlyph).toInt(), QRectF(left, cy - 9, 18, 18), tint);

	const QFont title = [&]() {
		QFont f = option.font;
		f.setBold(current);
		return f;
	}();
	const QFont small = Small(option.font);
	const QFontMetrics tm(title), sm(small);
	const double x = left + 28, w = r.right() - x - 8;
	const double top = cy - (tm.height() + sm.height()) / 2.0;
	p->setFont(title);
	p->setPen(missing ? error : done ? muted : text);
	p->drawText(QRectF(x, top, w, tm.height()), Qt::AlignLeft | Qt::AlignVCenter,
		    tm.elidedText(index.data(RowTitle).toString(), Qt::ElideRight, (int)w));
	p->setFont(small);
	p->setPen(missing ? error : current ? Mix(text, base, 0.15) : muted);
	p->drawText(QRectF(x, top + tm.height(), w, sm.height()), Qt::AlignLeft | Qt::AlignVCenter,
		    sm.elidedText(index.data(RowDetail).toString(), Qt::ElideRight, (int)w));
	p->restore();
}
