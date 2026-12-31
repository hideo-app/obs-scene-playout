// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.
//
// Test plugin: makes some scenes in the real OBS, builds the lists with the
// dialogs of the dock, plays them and checks what is on air. The second run
// (SP_UI_PHASE=2) checks what was saved. See CMakeLists.txt.

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QEventLoop>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>

#include <cstdarg>
#include <cstdio>
#include <functional>
#include <string>

static QString g_out;

/* obs64.exe has no console */
static void Log(const char *format, ...)
{
	FILE *f = fopen((g_out + "/ui.log").toUtf8().constData(), "a");
	if (!f)
		return;
	va_list a;
	va_start(a, format);
	vfprintf(f, format, a);
	va_end(a);
	fclose(f);
}
#define printf Log
#include "check.hpp"

OBS_DECLARE_MODULE()

static void Wait(int ms)
{
	QEventLoop loop;
	QTimer::singleShot(ms, &loop, &QEventLoop::quit);
	loop.exec();
}

static QWidget *g_dock;
template<class W> static W *Find(const char *name)
{
	W *w = g_dock->findChild<W *>(name);
	if (!w)
		printf("FAIL no widget %s\n", name), fails++;
	return w;
}
static void Next(int wait = 200)
{
	Find<QPushButton>("spNext")->click();
	Wait(wait);
}
static void Back(int wait = 200)
{
	Find<QPushButton>("spBack")->click();
	Wait(wait);
}
static void SetActive(bool on)
{
	auto *b = Find<QToolButton>("spActive");
	if (b->isChecked() != on)
		b->click();
	Wait(200);
}
static std::string Text(const char *label)
{
	return Find<QLabel>(label)->text().toStdString();
}
static void Pick(QDialog *d, const char *combo, const QString &text)
{
	auto *c = d->findChild<QComboBox *>(combo);
	const int i = c ? c->findText(text) : -1;
	if (i < 0) {
		printf("FAIL '%s' not in %s\n", text.toUtf8().constData(), combo);
		fails++;
		return;
	}
	c->setCurrentIndex(i);
}

/* Chooses a type in the menu of the + button, fills the dialog and accepts it */
static void Add(int type, const std::function<void(QDialog *)> &fill, const char *shot = nullptr)
{
	QTimer::singleShot(150, qApp, [&]() {
		auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		CHECK(d != nullptr);
		if (!d)
			return;
		fill(d);
		if (shot)
			d->grab().save(g_out + "/" + shot);
		d->accept();
	});
	Find<QListWidget>("spList")->clearSelection();
	Find<QToolButton>("spAdd")->menu()->actions()[type]->trigger();
	Wait(50);
}
static void ShowScene(const char *name)
{
	auto *c = Find<QComboBox>("spScenes");
	c->setCurrentIndex(c->findText(name));
	emit c->activated(c->currentIndex());
	Wait(50);
}

static OBSSourceAutoRelease Program()
{
	OBSSourceAutoRelease t = obs_get_output_source(0);
	return obs_transition_get_active_source(t);
}
/* what is really put out: a copy of the scene, in studio mode */
static bool OnAir(const char *scene)
{
	OBSSourceAutoRelease p = Program();
	return p && strcmp(obs_source_get_name(p), scene) == 0;
}
static bool Shown(const char *source)
{
	OBSSourceAutoRelease p = Program();
	obs_sceneitem_t *i = obs_scene_find_source_recursive(obs_scene_from_source(p), source);
	return i && obs_sceneitem_visible(i);
}

static obs_sceneitem_t *Color(obs_scene_t *scene, const char *name, uint32_t color, float x)
{
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_int(d, "color", 0xff000000 | color);
	obs_data_set_int(d, "width", 300);
	obs_data_set_int(d, "height", 300);
	OBSSourceAutoRelease s = obs_source_create("color_source", name, d, nullptr);
	obs_sceneitem_t *i = obs_scene_add(scene, s);
	vec2 pos = {x, 100};
	obs_sceneitem_set_pos(i, &pos);
	return i;
}

static void Build()
{
	obs_scene_t *a = obs_scene_create("Intro"), *b = obs_scene_create("Main");
	Color(a, "Title", 0x2020ff, 0);
	Color(a, "Logo", 0x20ff20, 320);
	/* an item in a group, and one with a show transition */
	obs_sceneitem_t *inGroup = Color(a, "Sponsor", 0xff2020, 640);
	obs_scene_insert_group(a, "Group", &inGroup, 1);
	Color(b, "Chart", 0x20ffff, 0);
	OBSSourceAutoRelease fade = obs_source_create_private("fade_transition", "item", nullptr);
	obs_sceneitem_set_transition(obs_scene_find_source(b, "Chart"), true, fade);

	OBSSourceAutoRelease filter = obs_source_create_private("color_filter_v2", "Tint", nullptr);
	obs_source_filter_add(obs_scene_get_source(a), filter);

	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_string(d, "local_file", getenv("SP_UI_CLIP"));
	obs_data_set_bool(d, "restart_on_activate", false);
	OBSSourceAutoRelease clip = obs_source_create("ffmpeg_source", "Clip", d, nullptr);
	obs_scene_add(b, clip);
	Wait(300);

	ShowScene("Intro");
	Add(0, [](QDialog *q) { Pick(q, "target", "Title"); }, "dialog-show.png");
	Add(0, [](QDialog *q) {
		Pick(q, "target", "Group / Sponsor");
		q->findChild<QComboBox *>("trigger")->setCurrentIndex(1);
		q->findChild<QDoubleSpinBox *>("delay")->setValue(0.3);
	});
	Add(2, [](QDialog *q) {
		Pick(q, "target", "Intro");
		Pick(q, "filter", "Tint");
	}, "dialog-filter.png");
	Add(0, [](QDialog *q) {
		Pick(q, "target", "Logo");
		q->findChild<QComboBox *>("on")->setCurrentIndex(1);
	});
	Add(6, [](QDialog *q) {
		Pick(q, "target", "Main");
		q->findChild<QComboBox *>("transition")->setCurrentIndex(
			q->findChild<QComboBox *>("transition")->findData("SP fade"));
		q->findChild<QDoubleSpinBox *>("duration")->setValue(0.6);
	}, "dialog-goto.png");

	ShowScene("Main");
	Add(4, [](QDialog *q) {
		Pick(q, "target", "Clip");
		q->findChild<QDoubleSpinBox *>("db")->setValue(-12);
		q->findChild<QComboBox *>("trigger")->setCurrentIndex(1);
	});
	Add(1, [](QDialog *q) {
		Pick(q, "target", "Clip");
		q->findChild<QCheckBox *>("untilEnd")->setChecked(true);
	}, "dialog-media.png");
	Add(0, [](QDialog *q) {
		Pick(q, "target", "Chart");
		q->findChild<QComboBox *>("trigger")->setCurrentIndex(2);
	});
	obs_scene_release(a);
	obs_scene_release(b);
}

static bool Tint()
{
	OBSSourceAutoRelease p = Program();
	OBSSourceAutoRelease f = obs_source_get_filter_by_name(p, "Tint");
	return f && obs_source_enabled(f);
}
static double Volume()
{
	OBSSourceAutoRelease s = obs_get_source_by_name("Clip");
	return obs_mul_to_db(obs_source_get_volume(s));
}
static obs_media_state Clip()
{
	OBSSourceAutoRelease s = obs_get_source_by_name("Clip");
	return obs_source_media_get_state(s);
}
static std::string CurrentTransition()
{
	OBSSourceAutoRelease t = obs_frontend_get_current_transition();
	return obs_source_get_name(t);
}

static void Play(bool studio)
{
	printf("-- %s\n", studio ? "studio mode" : "normal mode");
	SetActive(false);
	obs_frontend_set_preview_program_mode(studio);
	Wait(500);
	OBSSourceAutoRelease intro = obs_get_source_by_name("Intro"), main = obs_get_source_by_name("Main");
	obs_frontend_set_current_scene(intro);
	Wait(1000);
	CHECK(OnAir("Intro"));
	OBSSourceAutoRelease program = Program();
	CHECK((program != intro) == studio); /* the copy is really there */
	const std::string transition = CurrentTransition();
	const int duration = obs_frontend_get_transition_duration();

	SetActive(true);
	CHECK(!Shown("Title") && !Shown("Sponsor") && Shown("Logo") && !Tint());
	Next();
	CHECK(Shown("Title") && !Shown("Sponsor"));
	Wait(300);
	CHECK(Shown("Sponsor"));
	Next();
	CHECK(Tint());
	g_dock->grab().save(g_out + (studio ? "/dock-studio.png" : "/dock.png"));
	Next();
	CHECK(!Shown("Logo"));
	Back();
	CHECK(Shown("Logo") && Tint());
	Back();
	CHECK(!Tint() && Shown("Title"));
	Back();
	CHECK(!Shown("Title") && !Shown("Sponsor"));
	Next(500);
	Next();
	Next();

	/* to the other scene, with the transition of the action */
	Next(150);
	CHECK(CurrentTransition() == "SP fade");
	CHECK(!Find<QPushButton>("spNext")->isEnabled());
	Wait(1500);
	CHECK(OnAir("Main") && !Shown("Chart"));
	CHECK(CurrentTransition() == transition && obs_frontend_get_transition_duration() == duration);
	CHECK_NEAR(Volume(), -12, 0.1); /* on entry */
	CHECK(Text("spPosition").find("0") != std::string::npos);
	Next(700);
	CHECK(Clip() == OBS_MEDIA_STATE_PLAYING && !Shown("Chart"));
	Wait(2500); /* the clip lasts 2 s */
	CHECK(Shown("Chart"));

	/* back: the clip stops, then the other scene as it was left */
	Back();
	CHECK(!Shown("Chart"));
	Next(300);
	Back();
	CHECK(Clip() != OBS_MEDIA_STATE_PLAYING);
	Back(1500);
	CHECK(OnAir("Intro") && Shown("Title") && Shown("Sponsor") && !Shown("Logo") && Tint());

	/* by hand: it starts from the initial state; Back returns */
	Next(1800);
	Next(3200);
	CHECK(OnAir("Main") && Shown("Chart"));
	obs_frontend_set_current_scene(intro);
	Wait(1000);
	CHECK(OnAir("Intro") && !Shown("Title") && Shown("Logo") && !Tint());
	Back(1500);
	CHECK(OnAir("Main") && Shown("Chart"));

	/* from the list */
	Find<QToolButton>("spRestart")->click();
	Wait(400);
	CHECK(!Shown("Chart"));
	SetActive(false);
	CHECK(!Find<QPushButton>("spNext")->isEnabled());
}

static QString Row(int i)
{
	return Find<QListWidget>("spList")->item(i)->text();
}

static void Press(const char *name)
{
	struct Search {
		const char *name;
		obs_hotkey_id id;
	} search{name, OBS_INVALID_HOTKEY_ID};
	obs_enum_hotkeys(
		[](void *p, obs_hotkey_id id, obs_hotkey_t *key) {
			auto *s = (Search *)p;
			if (strcmp(obs_hotkey_get_name(key), s->name) == 0)
				s->id = id;
			return true;
		},
		&search);
	CHECK(search.id != OBS_INVALID_HOTKEY_ID);
	obs_hotkey_trigger_routed_callback(search.id, true);
	obs_hotkey_trigger_routed_callback(search.id, false);
	Wait(200);
}

static void DragAndHotkeys()
{
	SetActive(false);
	ShowScene("Intro");
	auto *list = Find<QListWidget>("spList");
	const QString first = Row(0), third = Row(2);
	auto drop = [&](int from, int to, bool below) {
		list->clearSelection();
		list->setCurrentRow(from);
		const QRect r = list->visualItemRect(list->item(to));
		QMimeData mime;
		QDropEvent e(QPointF(r.center().x(), below ? r.bottom() - 1 : r.top() + 1), Qt::MoveAction, &mime,
			     Qt::LeftButton, Qt::NoModifier);
		/* Qt delivers drops only during a real drag */
		struct Access : QListWidget {
			using QListWidget::dropEvent;
		};
		(list->*(&Access::dropEvent))(&e);
		Wait(200);
	};
	drop(0, 2, true);
	CHECK(Row(2).contains("Title") && Row(1).contains("Tint") && list->count() == 5);
	drop(2, 0, false);
	CHECK(Row(0) == first && Row(2) == third);

	OBSSourceAutoRelease intro = obs_get_source_by_name("Intro");
	obs_frontend_set_current_scene(intro);
	Wait(1000);
	Press("scene_playout.toggle");
	CHECK(!Shown("Title"));
	Press("scene_playout.next");
	CHECK(Shown("Title"));
	Press("scene_playout.back");
	CHECK(!Shown("Title"));
	Press("scene_playout.next");
	Press("scene_playout.restart");
	CHECK(!Shown("Title"));
	Press("scene_playout.toggle");
	Press("scene_playout.next");
	CHECK(!Shown("Title"));
}

static void Saved()
{
	/* the ids are still good after a restart */
	const char *scenes[] = {"Intro", "Main"};
	const int counts[] = {5, 3};
	for (int i = 0; i < 2; i++) {
		ShowScene(scenes[i]);
		auto *list = Find<QListWidget>("spList");
		CHECK(list->count() == counts[i]);
		for (int k = 0; k < list->count(); k++) {
			printf("  %s\n", list->item(k)->text().toUtf8().constData());
			CHECK(!list->item(k)->data(Qt::UserRole + 18).toBool() /* RowMissing */);
		}
	}
	Play(false);
	DragAndHotkeys();
	SetActive(true);
	Next(500);
	Next();
	Find<QListWidget>("spList")->clearSelection();
	g_dock->grab().save(g_out + "/dock-final.png");
	/* the big buttons are inside the dock */
	const QWidget *big = Find<QPushButton>("spNext");
	printf("  Next: y %d height %d hint %d min %d max %d, dock %d (min %d)\n", big->y(), big->height(),
	       big->sizeHint().height(), big->minimumHeight(), big->maximumHeight(), g_dock->height(),
	       g_dock->minimumSizeHint().height());
	CHECK(big->geometry().bottom() <= g_dock->height() - 6);
	auto *menu = Find<QToolButton>("spAdd")->menu();
	menu->ensurePolished();
	menu->adjustSize();
	menu->grab().save(g_out + "/menu.png");
	SetActive(false);
	g_dock->grab().save(g_out + "/dock-off.png");
}

static void Test()
{
	auto *window = (QMainWindow *)obs_frontend_get_main_window();
	auto *dock = window->findChild<QDockWidget *>("scene-playout-dock");
	CHECK(dock != nullptr);
	if (dock) {
		g_dock = dock->widget();
		dock->setFloating(true);
		dock->resize(380, 480);
		dock->show();
		Wait(500);
		if (std::string(getenv("SP_UI_PHASE")) == "1") {
			Build();
			Play(false);
			Play(true);
			obs_frontend_set_preview_program_mode(false);
			Wait(500);
		} else {
			Saved();
		}
	}
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	QTimer::singleShot(200, window, &QWidget::close);
}

bool obs_module_load(void)
{
	g_out = QString::fromUtf8(getenv("SP_UI_OUT"));
	obs_frontend_add_event_callback(
		[](enum obs_frontend_event e, void *) {
			if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING)
				QTimer::singleShot(1500, qApp, Test);
		},
		nullptr);
	return true;
}
