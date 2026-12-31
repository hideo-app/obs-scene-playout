// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#include "playout-model.hpp"

namespace playout {

bool HasState(const Action &a)
{
	return a.type == ActionType::Visibility || a.type == ActionType::Filter || a.type == ActionType::Mute ||
	       a.type == ActionType::Volume;
}

std::string TargetKey(const Action &a)
{
	switch (a.type) {
	case ActionType::Visibility:
		return "v:" + std::to_string(a.groupId) + ":" + std::to_string(a.itemId);
	case ActionType::Filter:
		return "f:" + a.source + ":" + (a.filter.empty() ? a.filterName : a.filter);
	case ActionType::Mute:
		return "m:" + a.source;
	case ActionType::Volume:
		return "l:" + a.source;
	default:
		return "";
	}
}

Value ValueOf(const Action &a)
{
	return a.type == ActionType::Volume ? Value{false, a.db} : Value{a.on, 0.0};
}

int StepCount(const List &list)
{
	int n = 0;
	for (const Action &a : list)
		n += a.trigger == Trigger::Click;
	return n;
}

int StepOf(const List &list, size_t index)
{
	int n = 0;
	for (size_t i = 0; i < list.size() && i <= index; i++)
		n += list[i].trigger == Trigger::Click;
	return n;
}

Range StepRange(const List &list, int step)
{
	Range r{list.size(), list.size()};
	int n = 0;
	if (step == 0)
		r.begin = 0;
	for (size_t i = 0; i < list.size(); i++) {
		if (list[i].trigger != Trigger::Click)
			continue;
		n++;
		if (n == step)
			r.begin = i;
		if (n == step + 1) {
			r.end = i;
			break;
		}
	}
	return r;
}

State InitialState(const List &list)
{
	State s;
	for (const Action &a : list)
		if (HasState(a))
			s.emplace(TargetKey(a), Setting{a, a.type == ActionType::Volume ? Value{false, a.dbBefore}
											: Value{!a.on, 0.0}});
	return s;
}

State StateAt(const List &list, int step)
{
	State s = InitialState(list);
	const size_t end = StepRange(list, step).end;
	for (size_t i = 0; i < end; i++)
		if (HasState(list[i]))
			s[TargetKey(list[i])] = Setting{list[i], ValueOf(list[i])};
	return s;
}

} // namespace playout
