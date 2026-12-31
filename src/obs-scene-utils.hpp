// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include <obs.hpp>

#include <cstdint>
#include <string>
#include <vector>

struct ItemRef {
	OBSSceneItem item;
	int64_t id = 0;
	int64_t groupId = 0;
	std::string name;  /* source name */
	std::string group; /* name of the group, if any */
	int occurrence = 0; /* 0 = first item with this source in the same place */
};

/* All the items of a scene, those in the groups too, from the top one */
std::vector<ItemRef> ListItems(obs_source_t *scene);

OBSSource SourceByUuid(const std::string &uuid);
OBSSource FindFilter(obs_source_t *source, const std::string &uuid, const std::string &name);

/* In studio mode OBS puts on air a private copy of the scene, whose items have
 * other ids: null if `scene` itself is on air, or is not on air at all */
OBSSource OnAirCopy(obs_source_t *scene);

/* The item, and the same one in the copy on air */
std::vector<OBSSceneItem> FindItems(obs_source_t *scene, int64_t groupId, int64_t itemId);
/* The source, and the one that stands for it on air if it is another: the
 * scene itself, a group, or any source with "duplicate sources" on */
std::vector<OBSSource> FindSources(obs_source_t *scene, const std::string &uuid);
