// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "playout-dock.hpp"
#include "action-dialog.hpp"
#include "action-row.hpp"
#include "action-text.hpp"
#include "glyphs.hpp"
#include "obs-scene-utils.hpp"
#include "playout-engine.hpp"

#include <obs-frontend-api.h>

#include <QComboBox>
#include <QDropEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

using namespace playout;

static std::string NewId()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
}

static QToolButton *Button(const QString &tip)
{
	auto *b = new QToolButton;
	b->setProperty("spTool", true);
	b->setIconSize({18, 18});
	b->setToolTip(tip);
	b->setAccessibleName(tip);
	b->setAutoRaise(true);
	return b;
}

/* Rows dragged inside the list: the new order is asked for, the view does not
 * touch its rows */
class ActionList : public QListWidget {
public:
	std::function<void(int)> onDrop;

protected:
	void dropEvent(QDropEvent *e) override
	{
		int row = count();
		const QModelIndex i = indexAt(e->position().toPoint());
		if (i.isValid())
			row = i.row() + (e->position().y() > visualRect(i).center().y());
		/* not a "move", or the view would remove the rows itself */
		e->setDropAction(Qt::CopyAction);
		e->accept();
		stopAutoScroll();
		setState(NoState);
		viewport()->update();
		/* once the drag is over */
		QTimer::singleShot(0, this, [this, row]() { onDrop(row); });
	}
};

PlayoutDock::PlayoutDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("spDock");
	activeButton = new QToolButton;
	activeButton->setObjectName("spActive");
	activeButton->setCheckable(true);
	activeButton->setToolTip(T("Dock.Active.Tip"));
	activeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	activeButton->setIconSize({14, 14});
	scenes = new QComboBox;
	scenes->setObjectName("spScenes");
	scenes->setToolTip(T("Dock.Scene.Tip"));
	scenes->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	auto *top = new QHBoxLayout;
	top->setSpacing(6);
	top->addWidget(activeButton);
	top->addWidget(scenes, 1);

	auto *view = new ActionList;
	view->onDrop = [this](int row) { MoveTo(row); };
	list = view;
	list->setObjectName("spList");
	list->setItemDelegate(new ActionRowDelegate(list));
	list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	list->setDragDropMode(QAbstractItemView::InternalMove);
	list->setDefaultDropAction(Qt::MoveAction);
	list->setContextMenuPolicy(Qt::CustomContextMenu);
	list->setMouseTracking(true);
	list->setUniformItemSizes(true);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	hint = new QLabel(T("Dock.Empty"));
	hint->setObjectName("spHint");
	hint->setWordWrap(true);
	hint->setAlignment(Qt::AlignCenter);
	auto *over = new QVBoxLayout(list);
	over->addWidget(hint);
	hint->setAttribute(Qt::WA_TransparentForMouseEvents);

	add = Button(T("Dock.Add"));
	add->setObjectName("spAdd");
	add->setPopupMode(QToolButton::InstantPopup);
	auto *types = new QMenu(add);
	for (ActionType t : {ActionType::Visibility, ActionType::Media, ActionType::Filter, ActionType::Mute,
			     ActionType::Volume, ActionType::Wait, ActionType::GoTo})
		types->addAction(TypeName(t), this, [this, t]() { Add(t); })->setData((int)t);
	add->setMenu(types);
	edit = Button(T("Dock.Edit"));
	remove = Button(T("Dock.Remove"));
	up = Button(T("Dock.Up"));
	down = Button(T("Dock.Down"));
	position = new QLabel;
	position->setObjectName("spPosition");
	auto *tools = new QHBoxLayout;
	tools->setSpacing(2);
	for (QToolButton *b : {add, edit, remove, up, down})
		tools->addWidget(b);
	tools->addStretch();
	tools->addWidget(position);

	progress = new QProgressBar;
	progress->setObjectName("spProgress");
	progress->setTextVisible(false);
	progress->setFixedHeight(4);

	caption = new QLabel;
	caption->setObjectName("spCaption");
	upcoming = new QLabel;
	upcoming->setObjectName("spUpcoming");
	upcoming->setTextFormat(Qt::PlainText);
	upcoming->setWordWrap(true);
	for (QLabel *l : {caption, upcoming})
		l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	restart = Button(T("Dock.Restart"));
	restart->setObjectName("spRestart");
	back = new QPushButton(T("Dock.Back"));
	back->setObjectName("spBack");
	next = new QPushButton(T("Dock.Next"));
	next->setObjectName("spNext");
	next->setLayoutDirection(Qt::RightToLeft); /* the arrow after the text */
	for (QPushButton *b : {back, next}) {
		b->setIconSize({18, 18});
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	}
	auto *bottom = new QHBoxLayout;
	bottom->setSpacing(6);
	bottom->addWidget(restart, 0, Qt::AlignVCenter);
	bottom->addWidget(back, 2);
	bottom->addWidget(next, 3);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);
	layout->addLayout(top);
	layout->addWidget(list, 1);
	layout->addLayout(tools);
	layout->addWidget(progress);
	layout->addWidget(caption);
	layout->addWidget(upcoming);
	layout->addLayout(bottom);
	setMinimumWidth(260);
	ApplyTheme();

	connect(activeButton, &QToolButton::clicked, this, [](bool on) { sp::SetActive(on); });
	connect(scenes, &QComboBox::activated, this, [this](int i) {
		shown = scenes->itemData(i).toString().toStdString();
		Refresh();
	});
	connect(next, &QPushButton::clicked, this, []() { sp::Next(); });
	connect(back, &QPushButton::clicked, this, []() { sp::Back(); });
	connect(restart, &QToolButton::clicked, this, []() { sp::JumpTo(0); });
	connect(edit, &QToolButton::clicked, this, [this]() { Edit(list->currentRow()); });
	connect(remove, &QToolButton::clicked, this, &PlayoutDock::Remove);
	connect(up, &QToolButton::clicked, this, [this]() { Move(-1); });
	connect(down, &QToolButton::clicked, this, [this]() { Move(1); });
	connect(list, &QListWidget::itemSelectionChanged, this, &PlayoutDock::RefreshState);
	connect(list, &QListWidget::customContextMenuRequested, this, &PlayoutDock::Menu);
	connect(list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		const Engine &e = sp::GetEngine();
		const int row = list->row(item);
		if (e.Active() && e.Scene() == shown)
			sp::JumpTo(StepOf(e.GetList(shown), row));
		else
			Edit(row);
	});
	auto *del = new QShortcut(QKeySequence::Delete, list);
	del->setContext(Qt::WidgetShortcut);
	connect(del, &QShortcut::activated, this, &PlayoutDock::Remove);

	later.setSingleShot(true);
	later.setInterval(0);
	connect(&later, &QTimer::timeout, this, &PlayoutDock::RefreshNow);
	/* names and targets changed in OBS */
	regular.setInterval(2000);
	connect(&regular, &QTimer::timeout, this, [this]() {
		if (isVisible())
			Refresh();
	});
	regular.start();
	Refresh();
}

/* Colours and icons from the theme of OBS */
void PlayoutDock::ApplyTheme()
{
	const QPalette pal = QGuiApplication::palette();
	const QColor text = pal.color(QPalette::Text), base = pal.color(QPalette::Base),
		     accent = pal.color(QPalette::Highlight);
	const bool dark = IsDark(pal);
	auto mix = [&](double t) { return Mix(base, text, t).name(); };

	setStyleSheet(QString(R"(
#spDock QToolButton[spTool="true"] { background: transparent; border: none; border-radius: 4px; padding: 5px; }
#spDock QToolButton[spTool="true"]:hover { background: %1; }
#spDock QToolButton[spTool="true"]:pressed { background: %2; }
#spDock QToolButton::menu-indicator { image: none; width: 0; }
#spDock #spActive { background: #1e8528; color: white; border: none; border-radius: 4px;
	padding: 6px 12px; font-weight: bold; }
#spDock #spActive:hover { background: #25a231; }
#spDock #spActive:checked { background: #a1172e; }
#spDock #spActive:checked:hover { background: #c01c37; }
#spDock #spList { border: none; border-radius: 6px; padding: 2px; }
#spDock #spHint, #spDock #spPosition { color: %3; }
#spDock #spCaption { color: %3; font-size: 10px; font-weight: bold; }
#spDock #spUpcoming { font-weight: bold; }
#spDock #spProgress { background: %1; border: none; border-radius: 2px; }
#spDock #spProgress::chunk { background: %4; border-radius: 2px; }
#spDock #spBack, #spDock #spNext { height: 46px; min-height: 46px; max-height: 46px; border: none; border-radius: 6px; font-weight: bold;
	padding: 0 12px; }
#spDock #spBack { background: %1; color: %5; }
#spDock #spBack:hover { background: %2; }
#spDock #spNext { background: %4; color: %8; }
#spDock #spNext:hover { background: %6; }
#spDock #spBack:disabled, #spDock #spNext:disabled { background: %7; color: %3; }
)")
			      .arg(mix(0.12), mix(0.2), mix(0.62), accent.name(), text.name(),
				   Mix(accent, Qt::white, 0.12).name(), mix(0.06), TextOn(accent).name()));

	const std::pair<QToolButton *, Glyph> icons[] = {{add, Glyph::Plus},     {edit, Glyph::Pencil},
							 {remove, Glyph::Trash}, {up, Glyph::Up},
							 {down, Glyph::Down},    {restart, Glyph::Restart}};
	for (const auto &i : icons)
		i.first->setIcon(GlyphIcon(i.second, text, 18));
	back->setIcon(GlyphIcon(Glyph::Left, text, 18));
	QIcon arrow = GlyphIcon(Glyph::Right, TextOn(accent), 18);
	if (TextOn(accent) != TextOn(base)) /* it would not be seen on a disabled button */
		for (const QSize &size : arrow.availableSizes())
			arrow.addPixmap(GlyphIcon(Glyph::Right, text, 18).pixmap(size, QIcon::Disabled),
					QIcon::Disabled);
	next->setIcon(arrow);
	for (QAction *a : add->menu()->actions()) {
		const auto t = (ActionType)a->data().toInt();
		a->setIcon(GlyphIcon(GlyphOf(t), ColorOf(t, dark), 16));
	}
	Refresh();
}

void PlayoutDock::Refresh()
{
	later.start();
}

void PlayoutDock::Follow()
{
	const Engine &e = sp::GetEngine();
	if (e.Active()) {
		shown = e.Scene();
	} else {
		OBSSourceAutoRelease s = obs_frontend_preview_program_mode_active()
						 ? obs_frontend_get_current_preview_scene()
						 : obs_frontend_get_current_scene();
		shown = s ? obs_source_get_uuid(s) : "";
	}
	Refresh();
}

void PlayoutDock::RefreshNow()
{
	/* not while a row is dragged */
	if ((QGuiApplication::mouseButtons() & Qt::LeftButton) &&
	    list->viewport()->underMouse()) {
		later.start(100);
		return;
	}
	later.setInterval(0);
	RefreshScenes();
	RefreshList();
	RefreshState();
}

void PlayoutDock::RefreshScenes()
{
	QStringList names, ids;
	obs_frontend_source_list all = {};
	obs_frontend_get_scenes(&all);
	for (size_t i = 0; i < all.sources.num; i++) {
		names << QString::fromUtf8(obs_source_get_name(all.sources.array[i]));
		ids << QString::fromUtf8(obs_source_get_uuid(all.sources.array[i]));
	}
	obs_frontend_source_list_free(&all);

	bool same = scenes->count() == ids.size();
	for (int i = 0; same && i < ids.size(); i++)
		same = scenes->itemData(i).toString() == ids[i] && scenes->itemText(i) == names[i];
	if (!same) {
		scenes->clear();
		for (int i = 0; i < ids.size(); i++)
			scenes->addItem(names[i], ids[i]);
	}
	int i = scenes->findData(QString::fromStdString(shown));
	if (i < 0 && scenes->count()) {
		i = 0;
		shown = scenes->itemData(0).toString().toStdString();
	}
	if (scenes->currentIndex() != i)
		scenes->setCurrentIndex(i);
}

void PlayoutDock::RefreshList()
{
	const Engine &e = sp::GetEngine();
	const List &actions = e.GetList(shown);
	const bool live = e.Active() && e.Scene() == shown;

	filling = true;
	bool same = list->count() == (int)actions.size();
	for (int i = 0; same && i < list->count(); i++)
		same = list->item(i)->data(Qt::UserRole).toString().toStdString() == actions[i].id;
	if (!same) {
		list->clear();
		for (const Action &a : actions) {
			auto *item = new QListWidgetItem(list);
			item->setData(Qt::UserRole, QString::fromStdString(a.id));
			item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);
		}
	}

	const bool dark = IsDark(QGuiApplication::palette());
	int step = 0, currentRow = -1;
	for (size_t i = 0; i < actions.size(); i++) {
		const Action &a = actions[i];
		const ActionLabel label = Label(shown, a);
		const QString what = Describe(shown, a);
		if (a.trigger == Trigger::Click)
			step++;
		const bool current = live && step == e.Step();
		if (current && currentRow < 0)
			currentRow = (int)i;

		QStringList detail{a.note.empty() ? label.what : what};
		if (a.trigger != Trigger::Click)
			detail << T(a.trigger == Trigger::WithPrevious ? "Text.With" : "Text.After");
		if (a.delayMs)
			detail << T("Text.Delay").arg(SecondsText(a.delayMs));
		if (label.missing)
			detail.prepend(T("Dock.Missing"));

		QListWidgetItem *item = list->item((int)i);
		item->setText(what); /* for screen readers and the keyboard search */
		item->setData(RowTitle, a.note.empty() ? label.target : QString::fromStdString(a.note));
		item->setData(RowDetail, detail.join(QString::fromUtf8("  ·  ")));
		item->setData(RowGlyph, (int)GlyphOf(a));
		item->setData(RowColor, ColorOf(a.type, dark));
		item->setData(RowTrigger, (int)a.trigger);
		item->setData(RowStep, step);
		item->setData(RowLast, i + 1 == actions.size() || actions[i + 1].trigger == Trigger::Click);
		item->setData(RowState, !live                     ? StatePlain
					: current                 ? StateCurrent
					: step < e.Step()         ? StateDone
					: step == e.Step() + 1    ? StateNext
								  : StatePlain);
		item->setData(RowMissing, label.missing);
		static const char *tips[] = {"Trigger.Click", "Trigger.With", "Trigger.After"};
		item->setToolTip(T(tips[(int)a.trigger]) + "\n" + what);
	}
	if (currentRow >= 0 && list->property("spCurrent").toInt() != currentRow + 1)
		list->scrollToItem(list->item(currentRow), QAbstractItemView::PositionAtCenter);
	list->setProperty("spCurrent", currentRow + 1);
	hint->setVisible(actions.empty());
	filling = false;
}

void PlayoutDock::RefreshState()
{
	if (filling)
		return;
	const Engine &e = sp::GetEngine();
	activeButton->setChecked(e.Active());
	activeButton->setText(T(e.Active() ? "Dock.Active" : "Dock.Inactive"));
	activeButton->setIcon(GlyphIcon(e.Active() ? Glyph::Stop : Glyph::Play, Qt::white, 14));

	const std::vector<int> rows = SelectedRows();
	add->setEnabled(!shown.empty());
	edit->setEnabled(rows.size() == 1);
	remove->setEnabled(!rows.empty());
	up->setEnabled(rows.size() == 1 && rows[0] > 0);
	down->setEnabled(rows.size() == 1 && rows[0] + 1 < list->count());

	next->setEnabled(e.CanNext());
	back->setEnabled(e.CanBack());
	restart->setEnabled(e.Active() && !e.Switching());

	if (!e.Active()) {
		position->clear();
		progress->setRange(0, 1);
		progress->setValue(0);
		caption->clear();
		upcoming->setText(T("Dock.Off"));
		return;
	}
	const List &actions = e.GetList(e.Scene());
	const int count = StepCount(actions);
	position->setText(T("Dock.Position").arg(e.Step()).arg(count));
	progress->setRange(0, std::max(1, count));
	progress->setValue(count ? e.Step() : 1);

	const int i = e.NextIndex();
	QString title, text;
	if (e.Switching()) {
		text = T("Dock.Switching");
	} else if (i < 0) {
		text = T(actions.empty() ? "Dock.NoActions" : "Dock.End");
	} else {
		title = T(e.Running() ? "Dock.Skip" : "Dock.Upcoming");
		text = actions[i].note.empty() ? Describe(e.Scene(), actions[i])
					       : QString::fromStdString(actions[i].note);
	}
	if (e.LastError() == Engine::Error::MissingScene)
		title = T("Dock.MissingScene");
	caption->setText(title);
	upcoming->setText(text);
}

std::vector<int> PlayoutDock::SelectedRows() const
{
	std::vector<int> rows;
	for (int i = 0; i < list->count(); i++)
		if (list->item(i)->isSelected())
			rows.push_back(i);
	return rows;
}

void PlayoutDock::Commit(List actions, const std::string &select)
{
	sp::SetList(shown, std::move(actions));
	RefreshNow();
	for (int i = 0; i < list->count() && !select.empty(); i++)
		if (list->item(i)->data(Qt::UserRole).toString().toStdString() == select)
			list->setCurrentRow(i);
	RefreshState();
}

void PlayoutDock::Add(ActionType type)
{
	Action a;
	a.id = NewId();
	a.type = type;
	if (type == ActionType::Wait)
		a.trigger = Trigger::AfterPrevious;
	const std::string scene = shown;
	const std::vector<int> rows = SelectedRows();
	ActionDialog dialog(scene, a, window());
	if (dialog.exec() != QDialog::Accepted)
		return;
	/* the scene on air may have changed meanwhile */
	shown = scene;
	a = dialog.Result();
	List actions = sp::GetEngine().GetList(shown);
	const size_t at = rows.empty() ? actions.size() : std::min(actions.size(), (size_t)rows.back() + 1);
	actions.insert(actions.begin() + at, a);
	Commit(std::move(actions), a.id);
}

void PlayoutDock::Edit(int row)
{
	const List &now = sp::GetEngine().GetList(shown);
	if (row < 0 || row >= (int)now.size())
		return;
	const std::string scene = shown;
	const Action old = now[row];
	ActionDialog dialog(scene, old, window());
	if (dialog.exec() != QDialog::Accepted)
		return;
	shown = scene;
	List actions = sp::GetEngine().GetList(shown);
	for (Action &a : actions)
		if (a.id == old.id)
			a = dialog.Result();
	Commit(std::move(actions), old.id);
}

void PlayoutDock::Remove()
{
	const std::vector<int> rows = SelectedRows();
	if (rows.empty())
		return;
	List actions = sp::GetEngine().GetList(shown);
	for (auto r = rows.rbegin(); r != rows.rend(); ++r)
		if (*r < (int)actions.size())
			actions.erase(actions.begin() + *r);
	const size_t near = std::min((size_t)rows.front(), actions.empty() ? 0 : actions.size() - 1);
	const std::string select = actions.empty() ? "" : actions[near].id;
	Commit(std::move(actions), select);
}

void PlayoutDock::Duplicate()
{
	const std::vector<int> rows = SelectedRows();
	List actions = sp::GetEngine().GetList(shown);
	if (rows.empty() || rows.back() >= (int)actions.size())
		return;
	List copies;
	for (int r : rows) {
		copies.push_back(actions[r]);
		copies.back().id = NewId();
	}
	const std::string select = copies.back().id;
	actions.insert(actions.begin() + rows.back() + 1, copies.begin(), copies.end());
	Commit(std::move(actions), select);
}

void PlayoutDock::Move(int by)
{
	const std::vector<int> rows = SelectedRows();
	List actions = sp::GetEngine().GetList(shown);
	if (rows.size() != 1 || rows[0] + by < 0 || rows[0] + by >= (int)actions.size())
		return;
	std::swap(actions[rows[0]], actions[rows[0] + by]);
	const std::string id = actions[rows[0] + by].id;
	Commit(std::move(actions), id);
}

/* The selected rows were dragged before `row` */
void PlayoutDock::MoveTo(int row)
{
	const std::vector<int> rows = SelectedRows();
	const List old = sp::GetEngine().GetList(shown);
	if (rows.empty() || rows.back() >= (int)old.size())
		return;
	List before, moved, after;
	for (int i = 0; i < (int)old.size(); i++) {
		const bool selected = std::find(rows.begin(), rows.end(), i) != rows.end();
		(selected ? moved : i < row ? before : after).push_back(old[i]);
	}
	const std::string id = moved.front().id;
	before.insert(before.end(), moved.begin(), moved.end());
	before.insert(before.end(), after.begin(), after.end());
	Commit(std::move(before), id);
}

void PlayoutDock::Menu(const QPoint &at)
{
	QListWidgetItem *item = list->itemAt(at);
	if (!item)
		return;
	const Engine &e = sp::GetEngine();
	const int row = list->row(item);
	const int step = StepOf(e.GetList(shown), row);
	QMenu menu(this);
	QAction *jump = menu.addAction(T("Dock.Jump"), this, [step]() { sp::JumpTo(step); });
	jump->setEnabled(e.Active() && e.Scene() == shown && !e.Switching());
	menu.addSeparator();
	menu.addAction(T("Dock.Edit"), this, [this, row]() { Edit(row); });
	menu.addAction(T("Dock.Duplicate"), this, &PlayoutDock::Duplicate);
	QMenu *start = menu.addMenu(T("Edit.Trigger"));
	static const char *names[] = {"Trigger.Click", "Trigger.With", "Trigger.After"};
	for (int t = 0; t < 3; t++)
		start->addAction(T(names[t]), this, [this, t]() {
			List actions = sp::GetEngine().GetList(shown);
			for (int r : SelectedRows())
				if (r < (int)actions.size())
					actions[r].trigger = (Trigger)t;
			Commit(std::move(actions), "");
		});
	menu.addSeparator();
	menu.addAction(T("Dock.Remove"), this, &PlayoutDock::Remove);
	menu.exec(list->viewport()->mapToGlobal(at));
}
