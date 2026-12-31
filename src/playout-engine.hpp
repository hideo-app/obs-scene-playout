// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace playout {

enum class MediaStatus { Missing, Idle, Playing };

/* What the engine needs from OBS */
class Host {
public:
	virtual ~Host() = default;

	/* Forward: always done, even if the value is already the same */
	virtual void Apply(const std::string &scene, const Action &a, Value v) = 0;
	/* Going back, jumps, entry: only the differences */
	virtual void ApplyState(const std::string &scene, const State &s) = 0;
	virtual void Media(const std::string &scene, const Action &a, MediaOp op) = 0;
	virtual MediaStatus GetMedia(const std::string &scene, const Action &a) = 0;
	/* Stops the media the list is going to start, if it is not on air */
	virtual void PrepareMedia(const std::string &scene, const Action &a) = 0;
	/* Off air: puts the items back to the initial state */
	virtual void PrepareScene(const std::string &scene) = 0;

	virtual bool SceneExists(const std::string &scene) = 0;
	/* false: could not switch */
	virtual bool SwitchScene(const std::string &scene, const std::string &transition, int transitionMs) = 0;
	virtual bool Transitioning() = 0;

	/* Position or state changed */
	virtual void Changed() = 0;
};

/* Moves through the steps. One thread; time comes from the caller, in ms. */
class Engine {
public:
	enum class Error { None, MissingScene };

	explicit Engine(Host &h) : host(h) {}

	const List &GetList(const std::string &scene) const;
	void SetList(const std::string &scene, List list);
	const std::unordered_map<std::string, List> &Lists() const { return lists; }
	/* Another scene collection: also stops the playout */
	void SetLists(std::unordered_map<std::string, List> l);

	void Activate(const std::string &scene, int64_t now);
	void Deactivate();
	bool Active() const { return active; }

	void Next(int64_t now);
	void Back(int64_t now);
	/* To the end of a step of the current scene. 0 = as on entry, and runs its actions */
	void JumpTo(int step, int64_t now);

	/* The program scene is `scene`: ignored if the engine knows already */
	void OnSceneChanged(const std::string &scene, bool transitioning, int64_t now);
	void OnTransitionEnd(int64_t now);
	/* Call it every few ms while Busy() */
	void Tick(int64_t now);

	const std::string &Scene() const { return scene; }
	int Step() const { return step; }
	bool Switching() const { return switching; }
	/* Actions of the current step still to run (delays, media to wait for) */
	bool Running() const { return running && !held; }
	bool Busy() const { return active && (switching || Running()); }
	bool CanNext() const;
	bool CanBack() const;
	/* Index of the action Next() starts with, -1 = end of the list */
	int NextIndex() const;
	Error LastError() const { return error; }

private:
	struct Place {
		std::string scene;
		int step;
	};

	bool Bounce(int64_t now);
	void StartStep(int s, int64_t now);
	void Execute(size_t index, int64_t now);
	void FinishStep(int64_t now);
	void GoTo(const Action &a, int64_t now);
	void SettleAt(int s);
	void UndoMedia(int toStep);
	void ClearRun();
	void Remember();
	void BeginSwitch(const std::string &from, bool run, int64_t now, const std::string &transition, int ms);
	void RunDue(int64_t now);

	Host &host;
	std::unordered_map<std::string, List> lists;
	std::vector<Place> history;

	bool active = false;
	std::string scene;
	int step = 0;
	Error error = Error::None;

	/* actions of the step being run: [next, end) */
	bool running = false;
	bool held = false; /* waits for Next(), not for the time */
	size_t next = 0, end = 0;
	size_t done = 0; /* actions executed since the scene start: [0, done) */
	int64_t prevStart = 0, prevEnd = 0;
	int waitMedia = -1; /* index of the media whose end is prevEnd */
	bool mediaSeen = false;

	bool ticking = false;
	bool switching = false;
	bool runAfterSwitch = false;
	int64_t switchStart = 0;
	std::string leaving;

	int64_t lastPress = -1000000;
};

} // namespace playout
