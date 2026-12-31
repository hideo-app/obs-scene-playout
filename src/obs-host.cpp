// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "obs-host.hpp"
#include "obs-scene-utils.hpp"

#include <obs-frontend-api.h>

#include <QTimer>
#include <cmath>

using namespace playout;

static OBSSource Transition(const QString &name)
{
	OBSSource found;
	obs_frontend_source_list list = {};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num; i++)
		if (name == QString::fromUtf8(obs_source_get_name(list.sources.array[i])))
			found = list.sources.array[i];
	obs_frontend_source_list_free(&list);
	return found;
}

void ObsHost::Set(const std::string &sceneId, const Action &a, Value v, bool always)
{
	const OBSSource scene = SourceByUuid(sceneId);
	bool found = false;

	if (a.type == ActionType::Visibility) {
		for (const OBSSceneItem &item : FindItems(scene, a.groupId, a.itemId)) {
			obs_sceneitem_set_visible(item, v.on);
			found = true;
		}
	} else {
		for (const OBSSource &s : FindSources(scene, a.source)) {
			if (a.type == ActionType::Filter) {
				const OBSSource f = FindFilter(s, a.filter, a.filterName);
				if (!f)
					continue;
				/* enabling a Move Transition filter again starts it again */
				if (always || obs_source_enabled(f) != v.on)
					obs_source_set_enabled(f, v.on);
			} else if (a.type == ActionType::Mute) {
				if (obs_source_muted(s) != v.on)
					obs_source_set_muted(s, v.on);
			} else if (a.type == ActionType::Volume) {
				const float volume = v.db <= -100.0 ? 0.0f : obs_db_to_mul((float)v.db);
				if (std::fabs(obs_source_get_volume(s) - volume) > 1e-5f)
					obs_source_set_volume(s, volume);
			}
			found = true;
		}
	}
	if (!found)
		blog(LOG_WARNING, "[scene-playout] target of an action not found: '%s'", a.name.c_str());
}

void ObsHost::Apply(const std::string &scene, const Action &a, Value v)
{
	Set(scene, a, v, true);
}

void ObsHost::ApplyState(const std::string &scene, const State &s)
{
	for (const auto &e : s)
		Set(scene, e.second.action, e.second.value, false);
}

/* with "duplicate sources" the media on air is the copy, not the one in the preview */
static OBSSource OnAirMedia(const std::string &scene, const Action &a)
{
	const std::vector<OBSSource> all = FindSources(SourceByUuid(scene), a.source);
	return all.empty() ? OBSSource() : all.back();
}

void ObsHost::Media(const std::string &scene, const Action &a, MediaOp op)
{
	const OBSSource s = OnAirMedia(scene, a);
	if (!s) {
		blog(LOG_WARNING, "[scene-playout] media not found: '%s'", a.name.c_str());
		return;
	}
	switch (op) {
	case MediaOp::None:
		break;
	case MediaOp::Restart:
		obs_source_media_restart(s);
		break;
	case MediaOp::Resume: {
		const obs_media_state state = obs_source_media_get_state(s);
		if (state == OBS_MEDIA_STATE_PAUSED)
			obs_source_media_play_pause(s, false);
		else if (state != OBS_MEDIA_STATE_PLAYING && state != OBS_MEDIA_STATE_OPENING &&
			 state != OBS_MEDIA_STATE_BUFFERING)
			obs_source_media_restart(s);
		break;
	}
	case MediaOp::Pause:
		if (obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING)
			obs_source_media_play_pause(s, true);
		break;
	case MediaOp::Stop:
		obs_source_media_stop(s);
		break;
	case MediaOp::Next:
		obs_source_media_next(s);
		break;
	}
}

MediaStatus ObsHost::GetMedia(const std::string &scene, const Action &a)
{
	const OBSSource s = OnAirMedia(scene, a);
	if (!s)
		return MediaStatus::Missing;
	switch (obs_source_media_get_state(s)) {
	case OBS_MEDIA_STATE_PLAYING:
	case OBS_MEDIA_STATE_OPENING:
	case OBS_MEDIA_STATE_BUFFERING:
	case OBS_MEDIA_STATE_PAUSED:
		return MediaStatus::Playing;
	default:
		return MediaStatus::Idle;
	}
}

void ObsHost::PrepareMedia(const std::string &, const Action &a)
{
	const OBSSource s = SourceByUuid(a.source);
	if (s && !obs_source_active(s) && obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING)
		obs_source_media_stop(s);
}

/* So that the scene is already right when it is chosen by hand in OBS */
void ObsHost::PrepareScene(const std::string &scene)
{
	TryPrepare(scene, 20);
}

void ObsHost::TryPrepare(const std::string &id, int attempts)
{
	if (!engine || !engine->Active() || engine->Scene() == id)
		return;
	const OBSSource scene = SourceByUuid(id);
	if (!scene)
		return;
	if (obs_source_active(scene)) {
		/* the transition is ending, or the scene is inside another one */
		if (attempts > 0)
			QTimer::singleShot(250, this, [this, id, attempts]() { TryPrepare(id, attempts - 1); });
		return;
	}
	for (const auto &e : InitialState(engine->GetList(id)))
		if (e.second.action.type == ActionType::Visibility)
			Set(id, e.second.action, e.second.value, false);
}

bool ObsHost::SceneExists(const std::string &scene)
{
	const OBSSource s = SourceByUuid(scene);
	return s && !obs_source_removed(s) && obs_scene_from_source(s);
}

bool ObsHost::SwitchScene(const std::string &id, const std::string &transition, int transitionMs)
{
	const OBSSource scene = SourceByUuid(id);
	OBSSourceAutoRelease current = obs_frontend_get_current_scene();
	if (!scene || current == scene)
		return false;

	RestoreTransition(false);
	if (!transition.empty()) {
		const OBSSource t = Transition(QString::fromStdString(transition));
		if (t) {
			OBSSourceAutoRelease user = obs_frontend_get_current_transition();
			userTransition = QString::fromUtf8(obs_source_get_name(user));
			userDuration = obs_frontend_get_transition_duration();
			changedTransition = true;
			obs_frontend_set_current_transition(t);
			obs_frontend_set_transition_duration(transitionMs);
		} else {
			blog(LOG_WARNING, "[scene-playout] transition not found: '%s'", transition.c_str());
		}
	}
	obs_frontend_set_current_scene(scene);
	return true;
}

void ObsHost::RestoreTransition(bool wait)
{
	if (!changedTransition)
		return;
	if (wait) {
		/* the sound of the transition may end after the picture */
		QTimer::singleShot(200, this, [this]() {
			if (engine && engine->Switching())
				return; /* a new one: its end comes here again */
			RestoreTransition(Transitioning());
		});
		return;
	}
	changedTransition = false;
	const OBSSource t = Transition(userTransition);
	if (t)
		obs_frontend_set_current_transition(t);
	obs_frontend_set_transition_duration(userDuration);
}

bool ObsHost::Transitioning()
{
	OBSSourceAutoRelease output = obs_get_output_source(0);
	if (!output || obs_source_get_type(output) != OBS_SOURCE_TYPE_TRANSITION)
		return false;
	const float t = obs_transition_get_time(output);
	return t > 0.0f && t < 1.0f;
}

void ObsHost::Changed()
{
	if (onChanged)
		onChanged();
}
