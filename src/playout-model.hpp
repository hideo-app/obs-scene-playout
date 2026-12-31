// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

/* The list of actions of a scene. No OBS or Qt here: see tests/test_engine.cpp */
namespace playout {

enum class ActionType { Visibility, Media, Filter, Mute, Volume, Wait, GoTo };

/* Click: starts a new step. The other two belong to the step they are in;
 * before the first Click they are step 0 and run by themselves on entry. */
enum class Trigger { Click, WithPrevious, AfterPrevious };

enum class MediaOp { None, Restart, Resume, Pause, Stop, Next };

struct Action {
	std::string id;
	ActionType type = ActionType::Visibility;
	Trigger trigger = Trigger::Click;
	int delayMs = 0;
	std::string note;

	/* target; `name` is only shown when the target is missing */
	int64_t itemId = 0;
	int64_t groupId = 0;    /* the group the item is in, 0 = none */
	std::string source;     /* source UUID */
	std::string filter;     /* filter UUID */
	std::string filterName; /* used if the UUID is not found */
	std::string name;

	bool on = true;         /* show / enable / mute */
	double db = 0.0;        /* volume */
	double dbBefore = 0.0;  /* volume when the scene starts */
	MediaOp op = MediaOp::Restart;
	MediaOp back = MediaOp::Stop; /* when going back over the action */
	bool untilEnd = false;  /* "after previous" waits for the end of the media */
	int durationMs = 1000;  /* wait */

	std::string scene;      /* go to: scene UUID */
	std::string transition; /* go to: name (the UUID of Cut and Fade changes), empty = current */
	int transitionMs = 300;
};

struct Value {
	bool on = false;
	double db = 0.0;
	bool operator==(const Value &o) const { return on == o.on && db == o.db; }
};

struct Setting {
	Action action; /* tells the target */
	Value value;
};

using List = std::vector<Action>;
using State = std::map<std::string, Setting>;

/* Has a value that can be set again when going back */
bool HasState(const Action &a);
std::string TargetKey(const Action &a);
Value ValueOf(const Action &a);

/* Steps: 0 .. StepCount, step 0 = the actions before the first Click */
int StepCount(const List &list);
int StepOf(const List &list, size_t index);
struct Range {
	size_t begin, end;
};
Range StepRange(const List &list, int step);

/* Before any action: the opposite of the first action on each target
 * (what is going to be shown starts hidden, and so on) */
State InitialState(const List &list);
/* After all the actions of `step` */
State StateAt(const List &list, int step);

} // namespace playout
