// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "obs-scene-utils.hpp"

#include <algorithm>

static std::vector<OBSSceneItem> Children(obs_scene_t *scene)
{
	std::vector<OBSSceneItem> items;
	if (scene)
		obs_scene_enum_items(
			scene,
			[](obs_scene_t *, obs_sceneitem_t *item, void *p) {
				((std::vector<OBSSceneItem> *)p)->emplace_back(item);
				return true;
			},
			&items);
	return items;
}

static void Append(std::vector<ItemRef> &out, obs_scene_t *scene, int64_t groupId, const std::string &group)
{
	std::vector<ItemRef> level;
	for (const OBSSceneItem &item : Children(scene)) {
		ItemRef r;
		r.item = item;
		r.id = obs_sceneitem_get_id(item);
		r.groupId = groupId;
		r.group = group;
		const char *name = obs_source_get_name(obs_sceneitem_get_source(item));
		r.name = name ? name : "";
		for (const ItemRef &o : level)
			r.occurrence += o.name == r.name;
		level.push_back(r);
	}
	/* OBS goes from the bottom to the top */
	for (auto r = level.rbegin(); r != level.rend(); ++r) {
		out.push_back(*r);
		if (obs_sceneitem_is_group(r->item))
			Append(out, obs_sceneitem_group_get_scene(r->item), r->id, r->name);
	}
}

std::vector<ItemRef> ListItems(obs_source_t *scene)
{
	std::vector<ItemRef> items;
	Append(items, obs_scene_from_source(scene), 0, "");
	return items;
}

OBSSource SourceByUuid(const std::string &uuid)
{
	if (uuid.empty())
		return nullptr;
	OBSSourceAutoRelease s = obs_get_source_by_uuid(uuid.c_str());
	return OBSSource(s.Get());
}

OBSSource FindFilter(obs_source_t *source, const std::string &uuid, const std::string &name)
{
	struct Search {
		const std::string &uuid;
		OBSSource found;
	} search{uuid, nullptr};
	if (!source)
		return nullptr;
	if (!uuid.empty())
		obs_source_enum_filters(
			source,
			[](obs_source_t *, obs_source_t *filter, void *p) {
				auto *s = (Search *)p;
				if (s->uuid == obs_source_get_uuid(filter))
					s->found = filter;
			},
			&search);
	if (search.found)
		return search.found;
	OBSSourceAutoRelease f = obs_source_get_filter_by_name(source, name.c_str());
	return OBSSource(f.Get());
}

OBSSource OnAirCopy(obs_source_t *scene)
{
	OBSSourceAutoRelease output = obs_get_output_source(0);
	if (!scene || !output)
		return nullptr;
	OBSSourceAutoRelease program;
	if (obs_source_get_type(output) == OBS_SOURCE_TYPE_TRANSITION)
		program = obs_transition_get_active_source(output);
	else
		program = obs_source_get_ref(output);
	if (!program || program == scene || !obs_scene_from_source(program))
		return nullptr;
	const char *a = obs_source_get_name(program), *b = obs_source_get_name(scene);
	return a && b && strcmp(a, b) == 0 ? OBSSource(program.Get()) : OBSSource();
}

std::vector<OBSSceneItem> FindItems(obs_source_t *scene, int64_t groupId, int64_t itemId)
{
	std::vector<OBSSceneItem> found;
	const std::vector<ItemRef> items = ListItems(scene);
	const ItemRef *ref = nullptr, *group = nullptr;
	for (const ItemRef &r : items) {
		if (r.id == itemId && r.groupId == groupId)
			ref = &r;
		if (groupId && r.id == groupId && !r.groupId)
			group = &r;
	}
	if (!ref)
		return found;
	found.push_back(ref->item);

	const OBSSource copy = OnAirCopy(scene);
	if (!copy)
		return found;
	const std::vector<ItemRef> copies = ListItems(copy);
	int64_t copyGroup = 0;
	if (group) {
		for (const ItemRef &r : copies)
			if (!r.groupId && r.name == group->name && r.occurrence == group->occurrence)
				copyGroup = r.id;
		if (!copyGroup)
			return found;
	}
	for (const ItemRef &r : copies)
		if (r.groupId == copyGroup && r.name == ref->name && r.occurrence == ref->occurrence)
			found.push_back(r.item);
	return found;
}

std::vector<OBSSource> FindSources(obs_source_t *scene, const std::string &uuid)
{
	std::vector<OBSSource> found;
	const OBSSource source = SourceByUuid(uuid);
	if (!source)
		return found;
	found.push_back(source);

	const OBSSource copy = OnAirCopy(scene);
	if (!copy)
		return found;
	if (source == scene) {
		found.push_back(copy);
		return found;
	}
	const std::string name = obs_source_get_name(source);
	for (const ItemRef &r : ListItems(copy)) {
		OBSSource s = obs_sceneitem_get_source(r.item);
		if (r.name == name && std::find(found.begin(), found.end(), s) == found.end())
			found.push_back(s);
	}
	return found;
}
