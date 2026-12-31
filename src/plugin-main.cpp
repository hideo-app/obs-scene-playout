// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <util/platform.h>

#include <QApplication>
#include <QPointer>
#include <QTimer>

#include "obs-host.hpp"
#include "playout-dock.hpp"
#include "playout-engine.hpp"
#include "storage.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("scene-playout", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Scene Playout";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Module.Description");
}

namespace {

ObsHost *g_host = nullptr;
playout::Engine *g_engine = nullptr;
QTimer *g_timer = nullptr;
QPointer<PlayoutDock> g_dock;
std::string g_lastScene; /* to follow the scene on air in the dock */
bool g_exiting = false;

struct Hotkey {
	const char *name;
	const char *text;
	void (*run)();
	obs_hotkey_id id;
};
Hotkey g_hotkeys[] = {
	{"scene_playout.next", "Hotkey.Next", []() { sp::Next(); }, OBS_INVALID_HOTKEY_ID},
	{"scene_playout.back", "Hotkey.Back", []() { sp::Back(); }, OBS_INVALID_HOTKEY_ID},
	{"scene_playout.restart", "Hotkey.Restart", []() { sp::JumpTo(0); }, OBS_INVALID_HOTKEY_ID},
	{"scene_playout.toggle", "Hotkey.Toggle", []() { sp::SetActive(!sp::GetEngine().Active()); },
	 OBS_INVALID_HOTKEY_ID},
};

int64_t Now()
{
	return (int64_t)(os_gettime_ns() / 1000000);
}

std::string CurrentScene()
{
	OBSSourceAutoRelease s = obs_frontend_get_current_scene();
	return s ? obs_source_get_uuid(s) : "";
}

void LoadHotkeys()
{
	char *path = obs_module_config_path("settings.json");
	OBSDataAutoRelease d = path ? obs_data_create_from_json_file_safe(path, "bak") : nullptr;
	bfree(path);
	for (const Hotkey &h : g_hotkeys) {
		OBSDataArrayAutoRelease keys = obs_data_get_array(d, h.name);
		if (keys)
			obs_hotkey_load(h.id, keys);
	}
}

void SaveHotkeys()
{
	char *dir = obs_module_config_path("");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	OBSDataAutoRelease d = obs_data_create();
	for (const Hotkey &h : g_hotkeys) {
		OBSDataArrayAutoRelease keys = obs_hotkey_save(h.id);
		obs_data_set_array(d, h.name, keys);
	}
	char *path = obs_module_config_path("settings.json");
	if (path)
		obs_data_save_json_safe(d, path, "tmp", "bak");
	bfree(path);
}

/* The state of the engine changed */
void OnChanged()
{
	if (g_exiting)
		return;
	if (g_engine->Busy() && !g_timer->isActive())
		g_timer->start();
	if (!g_dock)
		return;
	if (g_engine->Active() && g_engine->Scene() != g_lastScene) {
		g_lastScene = g_engine->Scene();
		g_dock->Follow();
	}
	g_dock->Refresh();
}

void OnSave(obs_data_t *data, bool saving, void *)
{
	if (saving)
		SaveLists(data, g_engine->Lists());
	else
		g_engine->SetLists(LoadLists(data));
}

void OnFrontendEvent(enum obs_frontend_event event, void *)
{
	if (g_exiting)
		return;
	switch (event) {
	case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
		g_engine->OnTransitionEnd(Now());
		g_host->RestoreTransition(true);
		break;

	/* the first one comes when the transition starts, but it is about the
	 * program only without studio mode; the others when it is over */
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
		if (!obs_frontend_preview_program_mode_active())
			g_engine->OnSceneChanged(CurrentScene(), true, Now());
		if (g_dock && !g_engine->Active())
			g_dock->Follow();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		g_engine->OnSceneChanged(CurrentScene(), false, Now());
		if (g_dock && !g_engine->Active())
			g_dock->Follow();
		break;

	case OBS_FRONTEND_EVENT_THEME_CHANGED:
		if (g_dock)
			g_dock->ApplyTheme();
		break;
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
		if (g_dock)
			g_dock->Refresh();
		break;

	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		sp::SetActive(false);
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		if (g_dock)
			g_dock->Follow();
		break;

	case OBS_FRONTEND_EVENT_EXIT:
		sp::SetActive(false);
		g_exiting = true;
		SaveHotkeys();
		delete g_timer;
		g_timer = nullptr;
		break;

	default:
		break;
	}
}

} // namespace

namespace sp {

playout::Engine &GetEngine()
{
	return *g_engine;
}

void Next()
{
	g_engine->Next(Now());
}

void Back()
{
	g_engine->Back(Now());
}

void JumpTo(int step)
{
	g_engine->JumpTo(step, Now());
}

void SetActive(bool active)
{
	if (active == g_engine->Active())
		return;
	g_lastScene.clear();
	if (active) {
		g_engine->Activate(CurrentScene(), Now());
	} else {
		g_engine->Deactivate();
		g_host->RestoreTransition(false);
	}
	blog(LOG_INFO, "[scene-playout] %s", g_engine->Active() ? "active" : "not active");
	if (g_dock)
		g_dock->Refresh();
}

void SetList(const std::string &scene, playout::List list)
{
	g_engine->SetList(scene, std::move(list));
	obs_frontend_save();
}

} // namespace sp

bool obs_module_load(void)
{
	g_host = new ObsHost;
	g_engine = new playout::Engine(*g_host);
	g_host->engine = g_engine;
	g_host->onChanged = OnChanged;

	g_timer = new QTimer;
	g_timer->setTimerType(Qt::PreciseTimer);
	g_timer->setInterval(10);
	QObject::connect(g_timer, &QTimer::timeout, g_timer, []() {
		g_engine->Tick(Now());
		if (!g_engine->Busy())
			g_timer->stop();
	});

	for (Hotkey &h : g_hotkeys)
		h.id = obs_hotkey_register_frontend(
			h.name, obs_module_text(h.text),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (!pressed)
					return;
				QMetaObject::invokeMethod(
					qApp,
					[run = ((Hotkey *)data)->run]() {
						if (!g_exiting)
							run();
					},
					Qt::QueuedConnection);
			},
			&h);
	LoadHotkeys();

	g_dock = new PlayoutDock;
	obs_frontend_add_dock_by_id("scene-playout-dock", obs_module_text("Dock.Title"), g_dock.data());
	obs_frontend_add_save_callback(OnSave, nullptr);
	obs_frontend_add_event_callback(OnFrontendEvent, nullptr);

	blog(LOG_INFO, "[scene-playout] loaded");
	return true;
}

void obs_module_unload(void)
{
	g_exiting = true;
	obs_frontend_remove_event_callback(OnFrontendEvent, nullptr);
	obs_frontend_remove_save_callback(OnSave, nullptr);
	for (Hotkey &h : g_hotkeys)
		obs_hotkey_unregister(h.id);
	delete g_timer;
	g_timer = nullptr;
	delete g_engine;
	g_engine = nullptr;
	delete g_host;
	g_host = nullptr;
}
