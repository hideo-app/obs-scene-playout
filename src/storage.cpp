// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "storage.hpp"

#include <obs.hpp>

#include <algorithm>

using namespace playout;

static const char *kKey = "scene-playout";
static const char *kTypes[] = {"visibility", "media", "filter", "mute", "volume", "wait", "goto"};
static const char *kTriggers[] = {"click", "with", "after"};
static const char *kMedia[] = {"none", "restart", "resume", "pause", "stop", "next"};

template<size_t N> static int Find(const char *const (&names)[N], const char *name)
{
	for (size_t i = 0; i < N; i++)
		if (strcmp(names[i], name) == 0)
			return (int)i;
	return -1;
}

static void SaveAction(obs_data_t *d, const Action &a)
{
	obs_data_set_string(d, "id", a.id.c_str());
	obs_data_set_string(d, "type", kTypes[(int)a.type]);
	obs_data_set_string(d, "trigger", kTriggers[(int)a.trigger]);
	obs_data_set_int(d, "delay_ms", a.delayMs);
	obs_data_set_string(d, "note", a.note.c_str());
	obs_data_set_string(d, "name", a.name.c_str());
	switch (a.type) {
	case ActionType::Visibility:
		obs_data_set_int(d, "item", a.itemId);
		obs_data_set_int(d, "group", a.groupId);
		obs_data_set_bool(d, "on", a.on);
		break;
	case ActionType::Media:
		obs_data_set_string(d, "source", a.source.c_str());
		obs_data_set_string(d, "op", kMedia[(int)a.op]);
		obs_data_set_string(d, "back", kMedia[(int)a.back]);
		obs_data_set_bool(d, "until_end", a.untilEnd);
		break;
	case ActionType::Filter:
		obs_data_set_string(d, "source", a.source.c_str());
		obs_data_set_string(d, "filter", a.filter.c_str());
		obs_data_set_string(d, "filter_name", a.filterName.c_str());
		obs_data_set_bool(d, "on", a.on);
		break;
	case ActionType::Mute:
		obs_data_set_string(d, "source", a.source.c_str());
		obs_data_set_bool(d, "on", a.on);
		break;
	case ActionType::Volume:
		obs_data_set_string(d, "source", a.source.c_str());
		obs_data_set_double(d, "db", a.db);
		obs_data_set_double(d, "db_before", a.dbBefore);
		break;
	case ActionType::Wait:
		obs_data_set_int(d, "duration_ms", a.durationMs);
		break;
	case ActionType::GoTo:
		obs_data_set_string(d, "scene", a.scene.c_str());
		obs_data_set_string(d, "transition", a.transition.c_str());
		obs_data_set_int(d, "transition_ms", a.transitionMs);
		break;
	}
}

static bool LoadAction(obs_data_t *d, Action &a)
{
	const int type = Find(kTypes, obs_data_get_string(d, "type"));
	if (type < 0)
		return false; /* from a newer version */
	a.type = (ActionType)type;
	a.trigger = (Trigger)std::max(0, Find(kTriggers, obs_data_get_string(d, "trigger")));
	a.id = obs_data_get_string(d, "id");
	a.delayMs = std::clamp((int)obs_data_get_int(d, "delay_ms"), 0, 3600000);
	a.note = obs_data_get_string(d, "note");
	a.name = obs_data_get_string(d, "name");
	a.itemId = obs_data_get_int(d, "item");
	a.groupId = obs_data_get_int(d, "group");
	a.source = obs_data_get_string(d, "source");
	a.filter = obs_data_get_string(d, "filter");
	a.filterName = obs_data_get_string(d, "filter_name");
	a.on = obs_data_get_bool(d, "on");
	a.db = std::clamp(obs_data_get_double(d, "db"), -100.0, 26.0);
	a.dbBefore = std::clamp(obs_data_get_double(d, "db_before"), -100.0, 26.0);
	a.op = (MediaOp)std::max(0, Find(kMedia, obs_data_get_string(d, "op")));
	a.back = (MediaOp)std::max(0, Find(kMedia, obs_data_get_string(d, "back")));
	a.untilEnd = obs_data_get_bool(d, "until_end");
	a.durationMs = std::clamp((int)obs_data_get_int(d, "duration_ms"), 0, 3600000);
	a.scene = obs_data_get_string(d, "scene");
	a.transition = obs_data_get_string(d, "transition");
	a.transitionMs = std::clamp((int)obs_data_get_int(d, "transition_ms"), 50, 20000);
	return true;
}

void SaveLists(obs_data_t *collection, const std::unordered_map<std::string, List> &lists)
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease scenes = obs_data_array_create();
	for (const auto &entry : lists) {
		/* deleted scenes stay in memory only, for the undo of OBS */
		OBSSourceAutoRelease scene = obs_get_source_by_uuid(entry.first.c_str());
		if (!scene)
			continue;
		OBSDataAutoRelease s = obs_data_create();
		OBSDataArrayAutoRelease actions = obs_data_array_create();
		for (const Action &a : entry.second) {
			OBSDataAutoRelease d = obs_data_create();
			SaveAction(d, a);
			obs_data_array_push_back(actions, d);
		}
		obs_data_set_string(s, "scene", entry.first.c_str());
		obs_data_set_array(s, "actions", actions);
		obs_data_array_push_back(scenes, s);
	}
	obs_data_set_int(root, "version", 1);
	obs_data_set_array(root, "scenes", scenes);
	obs_data_set_obj(collection, kKey, root);
}

std::unordered_map<std::string, List> LoadLists(obs_data_t *collection)
{
	std::unordered_map<std::string, List> lists;
	OBSDataAutoRelease root = obs_data_get_obj(collection, kKey);
	OBSDataArrayAutoRelease scenes = obs_data_get_array(root, "scenes");
	for (size_t i = 0; i < obs_data_array_count(scenes); i++) {
		OBSDataAutoRelease s = obs_data_array_item(scenes, i);
		OBSDataArrayAutoRelease actions = obs_data_get_array(s, "actions");
		List list;
		for (size_t k = 0; k < obs_data_array_count(actions); k++) {
			OBSDataAutoRelease d = obs_data_array_item(actions, k);
			Action a;
			if (LoadAction(d, a))
				list.push_back(std::move(a));
		}
		if (!list.empty())
			lists[obs_data_get_string(s, "scene")] = std::move(list);
	}
	return lists;
}
