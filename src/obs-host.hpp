// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-engine.hpp"

#include <QObject>
#include <QString>
#include <functional>

/* What the engine does, done in OBS. Everything runs in the UI thread. */
class ObsHost : public QObject, public playout::Host {
public:
	std::function<void()> onChanged;
	/* the state of the scenes is asked back to it */
	const playout::Engine *engine = nullptr;

	void Apply(const std::string &scene, const playout::Action &a, playout::Value v) override;
	void ApplyState(const std::string &scene, const playout::State &s) override;
	void Media(const std::string &scene, const playout::Action &a, playout::MediaOp op) override;
	playout::MediaStatus GetMedia(const std::string &scene, const playout::Action &a) override;
	void PrepareMedia(const std::string &scene, const playout::Action &a) override;
	void PrepareScene(const std::string &scene) override;
	bool SceneExists(const std::string &scene) override;
	bool SwitchScene(const std::string &scene, const std::string &transition, int transitionMs) override;
	bool Transitioning() override;
	void Changed() override;

	/* The transition chosen by the user, after one chosen by an action */
	void RestoreTransition(bool wait);

private:
	void Set(const std::string &scene, const playout::Action &a, playout::Value v, bool always);
	void TryPrepare(const std::string &scene, int attempts);

	bool changedTransition = false;
	QString userTransition;
	int userDuration = 300;
};
