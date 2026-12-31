// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "playout-engine.hpp"

#include <algorithm>
#include <set>

namespace playout {

static const size_t kMaxHistory = 500;
static const int64_t kBounceMs = 120;      /* two presses closer than this are one */
static const int64_t kMediaStartMs = 3000; /* time a media has to start playing */
static const int64_t kSwitchCheckMs = 500; /* then the end of the transition is polled */

const List &Engine::GetList(const std::string &s) const
{
	static const List empty;
	auto it = lists.find(s);
	return it == lists.end() ? empty : it->second;
}

void Engine::SetList(const std::string &s, List list)
{
	/* edited while on air: stay on the same step, which may have moved */
	if (active && s == scene) {
		const List &old = GetList(s);
		std::string id;
		if (step > 0)
			id = old[StepRange(old, step).begin].id;
		ClearRun();
		int found = -1;
		for (size_t i = 0; i < list.size() && !id.empty(); i++)
			if (list[i].id == id)
				found = StepOf(list, i);
		step = found >= 0 ? found : std::min(step, StepCount(list));
		done = StepRange(list, step).end;
	}
	if (list.empty())
		lists.erase(s);
	else
		lists[s] = std::move(list);
	host.Changed();
}

void Engine::SetLists(std::unordered_map<std::string, List> l)
{
	Deactivate();
	lists = std::move(l);
	host.Changed();
}

void Engine::ClearRun()
{
	running = held = false;
	waitMedia = -1;
}

void Engine::Activate(const std::string &s, int64_t now)
{
	Deactivate();
	if (s.empty())
		return;
	active = true;
	scene = s;
	error = Error::None;
	for (const auto &l : lists)
		if (l.first != s)
			host.PrepareScene(l.first);
	host.ApplyState(scene, InitialState(GetList(scene)));
	StartStep(0, now);
	host.Changed();
}

void Engine::Deactivate()
{
	if (!active)
		return;
	active = false;
	ClearRun();
	switching = false;
	history.clear();
	scene.clear();
	step = 0;
	done = 0;
	host.Changed();
}

/* A key that bounces must not skip a step */
bool Engine::Bounce(int64_t now)
{
	if (now - lastPress < kBounceMs)
		return true;
	lastPress = now;
	return false;
}

int Engine::NextIndex() const
{
	if (!active)
		return -1;
	if (running)
		return (int)next;
	const List &list = GetList(scene);
	const size_t i = StepRange(list, step).end;
	return i < list.size() ? (int)i : -1;
}

bool Engine::CanNext() const
{
	return active && !switching && NextIndex() >= 0;
}

bool Engine::CanBack() const
{
	return active && !switching && (step > 0 || !history.empty());
}

void Engine::StartStep(int s, int64_t now)
{
	const Range r = StepRange(GetList(scene), s);
	step = s;
	ClearRun();
	next = r.begin;
	end = r.end;
	done = r.begin;
	prevStart = prevEnd = now;
	running = next < end;
	if (!ticking)
		Tick(now);
}

void Engine::Tick(int64_t now)
{
	if (!active)
		return;
	ticking = true;
	RunDue(now);
	ticking = false;
}

void Engine::RunDue(int64_t now)
{
	/* the event may not come, e.g. a transition that was replaced */
	if (switching && now - switchStart >= kSwitchCheckMs && !host.Transitioning())
		OnTransitionEnd(now);

	while (running && !held && !switching) {
		const Action a = GetList(scene)[next];
		int64_t from = prevStart;
		if (a.trigger == Trigger::AfterPrevious) {
			if (waitMedia >= 0) {
				const MediaStatus m = host.GetMedia(scene, GetList(scene)[waitMedia]);
				mediaSeen = mediaSeen || m == MediaStatus::Playing;
				const bool over = m == MediaStatus::Missing ||
						  (m == MediaStatus::Idle &&
						   (mediaSeen || now - prevStart >= kMediaStartMs));
				if (!over)
					return;
				waitMedia = -1;
				prevEnd = now;
			}
			from = prevEnd;
		}
		const int64_t due = from + a.delayMs;
		if (now < due)
			return;
		if (a.type == ActionType::GoTo && host.Transitioning())
			return;
		const size_t i = next++;
		if (next >= end)
			running = false;
		waitMedia = -1;
		prevStart = due;
		prevEnd = due + (a.type == ActionType::Wait ? a.durationMs : 0);
		Execute(i, now);
		host.Changed();
		/* one scene per tick: scenes may lead to each other forever */
		if (a.type == ActionType::GoTo)
			return;
	}
}

void Engine::Execute(size_t index, int64_t now)
{
	const Action a = GetList(scene)[index];
	done = index + 1;
	if (HasState(a)) {
		host.Apply(scene, a, ValueOf(a));
	} else if (a.type == ActionType::Media) {
		host.Media(scene, a, a.op);
		if (a.untilEnd && (a.op == MediaOp::Restart || a.op == MediaOp::Resume)) {
			waitMedia = (int)index;
			mediaSeen = false;
		}
	} else if (a.type == ActionType::GoTo) {
		GoTo(a, now);
	}
}

/* Next() during a step: no more waiting */
void Engine::FinishStep(int64_t now)
{
	held = false;
	while (running) {
		const size_t i = next++;
		if (next >= end)
			running = false;
		const bool leave = GetList(scene)[i].type == ActionType::GoTo;
		Execute(i, now);
		if (leave)
			return;
	}
	waitMedia = -1;
}

void Engine::Next(int64_t now)
{
	if (!CanNext() || host.Transitioning() || Bounce(now))
		return;
	error = Error::None;
	if (running)
		FinishStep(now);
	else
		StartStep(step + 1, now);
	host.Changed();
}

/* Undoes the media actions after `toStep` (-1 = all of them), the last one first */
void Engine::UndoMedia(int toStep)
{
	const List &list = GetList(scene);
	const size_t first = toStep < 0 ? 0 : StepRange(list, toStep).end;
	for (size_t i = std::min(done, list.size()); i > first; i--) {
		const Action &a = list[i - 1];
		if (a.type == ActionType::Media && a.back != MediaOp::None)
			host.Media(scene, a, a.back);
	}
}

/* The step is over, but a "go to scene" in it is still to be done: Next() does it */
void Engine::SettleAt(int s)
{
	const List &list = GetList(scene);
	const Range r = StepRange(list, s);
	step = s;
	done = r.end;
	ClearRun();
	for (size_t i = r.begin; i < r.end; i++) {
		if (list[i].type != ActionType::GoTo)
			continue;
		running = held = true;
		next = i;
		end = r.end;
		done = i;
		break;
	}
}

void Engine::Back(int64_t now)
{
	if (!CanBack() || host.Transitioning() || Bounce(now))
		return;
	error = Error::None;

	if (step > 0) {
		UndoMedia(step - 1);
		SettleAt(step - 1);
		host.ApplyState(scene, StateAt(GetList(scene), step));
		host.Changed();
		return;
	}

	while (!history.empty()) {
		const Place p = history.back();
		history.pop_back();
		if (!host.SceneExists(p.scene))
			continue;
		const std::string from = scene;
		scene = p.scene;
		SettleAt(std::min(p.step, StepCount(GetList(scene))));
		host.ApplyState(scene, StateAt(GetList(scene), step));
		if (from != scene)
			BeginSwitch(from, false, now, "", 0);
		break;
	}
	host.Changed();
}

void Engine::JumpTo(int s, int64_t now)
{
	if (!active || switching || host.Transitioning())
		return;
	const List &list = GetList(scene);
	s = std::clamp(s, 0, StepCount(list));
	error = Error::None;

	if (s == 0) {
		UndoMedia(-1);
		host.ApplyState(scene, InitialState(list));
		StartStep(0, now);
	} else if (s < step) {
		UndoMedia(s);
		SettleAt(s);
		host.ApplyState(scene, StateAt(list, s));
	} else {
		/* only the last thing that would have happened to each media */
		const size_t from = done, to = StepRange(list, s).end;
		SettleAt(s);
		host.ApplyState(scene, StateAt(list, s));
		std::set<std::string> seen;
		std::vector<size_t> media;
		for (size_t i = to; i > from; i--)
			if (list[i - 1].type == ActionType::Media && seen.insert(list[i - 1].source).second)
				media.push_back(i - 1);
		for (auto i = media.rbegin(); i != media.rend(); ++i)
			host.Media(scene, list[*i], list[*i].op);
	}
	host.Changed();
}

void Engine::Remember()
{
	/* A step with only a "go to scene" shows nothing new: come back before it,
	 * or Back would need two presses */
	const List &list = GetList(scene);
	int s = step;
	const Range r = StepRange(list, s);
	if (s > 0 && done > r.begin && list[done - 1].type == ActionType::GoTo) {
		bool other = false;
		for (size_t i = r.begin; i + 1 < done; i++)
			other = other || list[i].type != ActionType::Wait;
		if (!other)
			s--;
	}
	history.push_back({scene, s});
	if (history.size() > kMaxHistory)
		history.erase(history.begin());
}

void Engine::BeginSwitch(const std::string &from, bool run, int64_t now, const std::string &transition, int ms)
{
	switching = true;
	runAfterSwitch = run;
	switchStart = now;
	leaving = from;
	if (!host.SwitchScene(scene, transition, ms))
		OnTransitionEnd(now);
}

void Engine::GoTo(const Action &a, int64_t now)
{
	const std::string target = a.scene, transition = a.transition;
	const int ms = a.transitionMs;
	if (!host.SceneExists(target)) {
		/* stay, and let Next() go on with the list */
		error = Error::MissingScene;
		ClearRun();
		return;
	}
	const std::string from = scene;
	Remember();
	if (target == from) {
		UndoMedia(-1);
		host.ApplyState(scene, InitialState(GetList(scene)));
		StartStep(0, now);
		return;
	}

	ClearRun();
	scene = target;
	step = 0;
	done = 0;
	const List &list = GetList(scene);
	host.ApplyState(scene, InitialState(list));
	std::set<std::string> seen;
	for (const Action &m : list)
		if (m.type == ActionType::Media && seen.insert(m.source).second &&
		    (m.op == MediaOp::Restart || m.op == MediaOp::Resume))
			host.PrepareMedia(scene, m);
	BeginSwitch(from, true, now, transition, ms);
}

void Engine::OnSceneChanged(const std::string &s, bool transitioning, int64_t now)
{
	if (!active || s.empty() || s == scene)
		return;
	/* changed by hand in OBS */
	const std::string from = scene;
	Remember();
	ClearRun();
	error = Error::None;
	scene = s;
	step = 0;
	done = 0;
	host.ApplyState(scene, InitialState(GetList(scene)));
	switching = true;
	runAfterSwitch = true;
	switchStart = now;
	leaving = from;
	if (!transitioning)
		OnTransitionEnd(now);
	host.Changed();
}

void Engine::OnTransitionEnd(int64_t now)
{
	if (!active || !switching)
		return;
	switching = false;
	if (!leaving.empty() && leaving != scene)
		host.PrepareScene(leaving);
	leaving.clear();
	if (runAfterSwitch)
		StartStep(0, now);
	host.Changed();
}

} // namespace playout
