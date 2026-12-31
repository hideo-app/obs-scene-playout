// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.
//
// Steps, going back and scene changes, with a fake OBS and a fake clock.

#include "playout-engine.hpp"
#include "check.hpp"

#include <set>

using namespace playout;

struct FakeHost : Host {
	std::map<std::string, Value> values; /* by target key */
	std::vector<std::string> log;        /* media and scenes */
	std::map<std::string, MediaStatus> media;
	std::set<std::string> scenes{"A", "B", "C"};
	std::string onAir = "A";
	bool transitioning = false;

	void Apply(const std::string &, const Action &a, Value v) override { values[TargetKey(a)] = v; }
	void ApplyState(const std::string &, const State &s) override
	{
		for (const auto &e : s)
			values[e.first] = e.second.value;
	}
	void Media(const std::string &, const Action &a, MediaOp op) override
	{
		static const char *names[] = {"none", "restart", "resume", "pause", "stop", "next"};
		log.push_back(a.source + ":" + names[(int)op]);
		media[a.source] = op == MediaOp::Restart || op == MediaOp::Resume ? MediaStatus::Playing
										  : MediaStatus::Idle;
	}
	MediaStatus GetMedia(const std::string &, const Action &a) override { return media[a.source]; }
	void PrepareMedia(const std::string &, const Action &a) override { log.push_back(a.source + ":prepare"); }
	void PrepareScene(const std::string &s) override { log.push_back("prepare " + s); }
	bool SceneExists(const std::string &s) override { return scenes.count(s) != 0; }
	bool SwitchScene(const std::string &s, const std::string &, int) override
	{
		if (onAir == s)
			return false;
		onAir = s;
		transitioning = true;
		return true;
	}
	bool Transitioning() override { return transitioning; }
	void Changed() override {}

	bool Shown(int item) { return values["v:0:" + std::to_string(item)].on; }
	bool Logged(const std::string &s)
	{
		for (const auto &l : log)
			if (l == s)
				return true;
		return false;
	}
};

static int counter = 0;
static Action Base(ActionType type, Trigger t, int delay = 0)
{
	Action a;
	a.id = std::to_string(++counter);
	a.type = type;
	a.trigger = t;
	a.delayMs = delay;
	return a;
}
static Action Show(int item, bool on = true, Trigger t = Trigger::Click, int delay = 0)
{
	Action a = Base(ActionType::Visibility, t, delay);
	a.itemId = item;
	a.on = on;
	return a;
}
static Action Play(const char *source, Trigger t = Trigger::Click, bool untilEnd = false)
{
	Action a = Base(ActionType::Media, t);
	a.source = source;
	a.untilEnd = untilEnd;
	return a;
}
static Action Wait(int ms, Trigger t)
{
	Action a = Base(ActionType::Wait, t);
	a.durationMs = ms;
	return a;
}
static Action Go(const char *scene, Trigger t = Trigger::Click)
{
	Action a = Base(ActionType::GoTo, t);
	a.scene = scene;
	return a;
}

struct Rig {
	FakeHost h;
	Engine e{h};
	int64_t now = 1000;
	void Next() { e.Next(now += 1000); }
	void Back() { e.Back(now += 1000); }
	void Run(int ms)
	{
		for (int i = 0; i < ms; i += 10)
			e.Tick(now += 10);
	}
	void EndTransition()
	{
		h.transitioning = false;
		e.OnTransitionEnd(now += 300);
	}
	void Start() { e.Activate("A", now); }
};

static void ForwardAndBack()
{
	Rig r;
	r.e.SetList("A", {Show(1), Show(2), Show(1, false)});
	r.h.values["v:0:1"].on = true; /* left on by hand */
	r.Start();
	CHECK(!r.h.Shown(1) && !r.h.Shown(2) && r.e.Step() == 0);
	CHECK(!r.e.CanBack());
	r.Next();
	CHECK(r.h.Shown(1) && !r.h.Shown(2));
	r.Next();
	r.Next();
	CHECK(!r.h.Shown(1) && r.h.Shown(2) && r.e.Step() == 3 && !r.e.CanNext());
	r.Next();
	CHECK(r.e.Step() == 3);
	r.Back();
	CHECK(r.h.Shown(1) && r.h.Shown(2) && r.e.Step() == 2);
	r.h.values["v:0:1"].on = false; /* by hand: going back repairs it */
	r.Back();
	CHECK(r.h.Shown(1) && !r.h.Shown(2));
	r.Back();
	r.Back();
	CHECK(!r.h.Shown(1) && r.e.Step() == 0);
}

static void Values()
{
	Rig r;
	Action v = Base(ActionType::Volume, Trigger::Click);
	v.source = "mic";
	v.db = -20;
	v.dbBefore = -3;
	Action hide = Show(1, false);
	r.e.SetList("A", {v, hide});
	r.Start();
	CHECK_NEAR(r.h.values["l:mic"].db, -3, 0.001);
	CHECK(r.h.Shown(1)); /* what is going to be hidden starts visible */
	r.Next();
	CHECK_NEAR(r.h.values["l:mic"].db, -20, 0.001);
	r.Back();
	CHECK_NEAR(r.h.values["l:mic"].db, -3, 0.001);
}

static void Timing()
{
	Rig r;
	r.e.SetList("A", {Show(1), Show(2, true, Trigger::WithPrevious), Show(3, true, Trigger::WithPrevious, 200),
			  Wait(500, Trigger::AfterPrevious), Show(4, true, Trigger::AfterPrevious, 100), Show(5)});
	r.Start();
	CHECK(StepCount(r.e.GetList("A")) == 2);
	r.Next();
	CHECK(r.h.Shown(1) && r.h.Shown(2) && !r.h.Shown(3) && r.e.Running());
	r.Run(190);
	CHECK(!r.h.Shown(3));
	r.Run(20);
	CHECK(r.h.Shown(3) && !r.h.Shown(4));
	r.Run(580);
	CHECK(!r.h.Shown(4));
	r.Run(20);
	CHECK(r.h.Shown(4) && !r.e.Running() && r.e.Step() == 1);

	/* Next during the wait finishes the step, without starting the next one */
	r.Back();
	CHECK(!r.h.Shown(1) && !r.h.Shown(4));
	r.Next();
	r.Next();
	CHECK(r.h.Shown(4) && !r.h.Shown(5) && r.e.Step() == 1);
	r.Next();
	CHECK(r.h.Shown(5));

	/* Back during the wait cancels what was still to come */
	r.Back();
	r.Back();
	r.Next();
	r.Back();
	r.Run(2000);
	CHECK(!r.h.Shown(1) && !r.h.Shown(3) && !r.h.Shown(4));
}

static void MediaEnd()
{
	Rig r;
	r.e.SetList("A", {Play("clip", Trigger::Click, true), Show(1, true, Trigger::AfterPrevious)});
	r.Start();
	r.Next();
	CHECK(r.h.Logged("clip:restart"));
	r.Run(5000);
	CHECK(!r.h.Shown(1));
	r.h.media["clip"] = MediaStatus::Idle;
	r.Run(20);
	CHECK(r.h.Shown(1));
	r.Back();
	CHECK(r.h.log.back() == "clip:stop");

	/* a media that never starts does not block the list */
	r.Next();
	r.h.media["clip"] = MediaStatus::Missing;
	r.Run(20);
	CHECK(r.h.Shown(1));
}

static void Scenes()
{
	Rig r;
	r.e.SetList("A", {Show(1), Go("B"), Show(9)});
	r.e.SetList("B", {Show(2, true, Trigger::AfterPrevious, 100), Show(3), Play("clip")});
	r.Start();
	CHECK(r.h.Logged("prepare B"));
	r.Next();
	r.Next();
	CHECK(r.e.Scene() == "B" && r.h.onAir == "B" && r.e.Switching() && r.h.Logged("clip:prepare"));
	r.Next(); /* ignored during the transition */
	r.Run(200);
	CHECK(r.e.Step() == 0 && !r.h.Shown(2) && !r.h.Shown(3));
	r.EndTransition();
	CHECK(r.h.log.back() == "prepare A");
	r.Run(120);
	CHECK(r.h.Shown(2)); /* automatic, on entry */
	r.Next();
	CHECK(r.h.Shown(3));
	r.Back();
	r.h.values["v:0:1"].on = false; /* as PrepareScene does */
	r.Back();
	CHECK(r.e.Scene() == "A" && r.e.Step() == 1 && r.h.Shown(1));
	r.EndTransition();
	r.Next();
	CHECK(r.e.Scene() == "B"); /* one press each way */
	r.EndTransition();
	r.Back();
	r.EndTransition();
	r.Back();
	CHECK(r.e.Scene() == "A" && r.e.Step() == 0 && !r.e.CanBack());
}

static void GoToWithOthers()
{
	/* the last picture of the scene has item 1 hidden: that is where Back returns */
	Rig r;
	r.e.SetList("A", {Show(1), Show(1, false), Go("B", Trigger::AfterPrevious)});
	r.Start();
	r.Next();
	r.Next();
	CHECK(r.e.Scene() == "B");
	r.EndTransition();
	r.Back();
	r.EndTransition();
	CHECK(r.e.Scene() == "A" && r.e.Step() == 2 && !r.h.Shown(1) && r.e.CanNext());
	r.Run(1000);
	CHECK(r.e.Scene() == "A"); /* it does not leave again by itself */
	r.Next();
	CHECK(r.e.Scene() == "B");
}

static void AutomaticScene()
{
	/* a scene that goes on by itself: Back can stay on it */
	Rig r;
	r.e.SetList("A", {Go("B")});
	r.e.SetList("B", {Wait(300, Trigger::WithPrevious), Go("C", Trigger::AfterPrevious)});
	r.Start();
	r.Next();
	r.EndTransition();
	r.Run(320);
	CHECK(r.e.Scene() == "C");
	r.EndTransition();
	r.Back();
	r.EndTransition();
	r.Run(2000);
	CHECK(r.e.Scene() == "B");
	r.Next();
	CHECK(r.e.Scene() == "C");
	r.EndTransition();
	r.Back();
	r.EndTransition();
	r.Back();
	CHECK(r.e.Scene() == "A" && r.e.Step() == 0);
}

static void Loops()
{
	/* must return, not hang or overflow the stack */
	Rig r;
	r.e.SetList("A", {Go("A", Trigger::WithPrevious)});
	r.Start();
	r.Run(20000);
	CHECK(r.e.Scene() == "A" && r.e.CanBack());
}

static void ManualAndMissing()
{
	Rig r;
	r.e.SetList("A", {Show(1), Go("X"), Show(2)});
	r.e.SetList("B", {Show(3)});
	r.Start();
	r.Next();
	r.Next();
	CHECK(r.e.Scene() == "A" && r.e.LastError() == Engine::Error::MissingScene);
	r.Next();
	CHECK(r.h.Shown(2) && r.e.LastError() == Engine::Error::None);

	r.h.onAir = "B";
	r.h.transitioning = true;
	r.e.OnSceneChanged("B", true, r.now);
	CHECK(r.e.Scene() == "B" && r.e.Step() == 0 && r.e.Switching());
	r.EndTransition();
	r.Back();
	CHECK(r.e.Scene() == "A" && r.e.Step() == 3 && r.h.onAir == "A" && r.h.Shown(2));
	/* the end of the transition was not notified */
	r.h.transitioning = false;
	r.Run(600);
	CHECK(!r.e.Switching());

	/* back to a scene that was deleted: skipped */
	r.h.onAir = "B";
	r.e.OnSceneChanged("B", false, r.now);
	r.h.scenes.erase("A");
	r.Back();
	CHECK(r.e.Scene() == "B");
}

static void Jumps()
{
	Rig r;
	r.e.SetList("A", {Show(1), Play("x"), Play("y"), Show(2), Go("B")});
	r.Start();
	r.e.JumpTo(4, r.now);
	CHECK(r.h.Shown(1) && r.h.Shown(2) && r.h.Logged("x:restart") && r.h.Logged("y:restart"));
	r.h.log.clear();
	r.e.JumpTo(1, r.now);
	CHECK(r.h.Shown(1) && !r.h.Shown(2));
	CHECK(r.h.log.size() == 2 && r.h.log[0] == "y:stop" && r.h.log[1] == "x:stop");
	r.e.JumpTo(5, r.now);
	CHECK(r.e.Scene() == "A" && r.e.CanNext());
	r.h.log.clear();
	r.e.JumpTo(0, r.now);
	CHECK(!r.h.Shown(1) && r.e.Step() == 0 && r.h.Logged("x:stop"));
}

static void EditAndBounce()
{
	Rig r;
	List l{Show(1), Show(2)};
	r.e.SetList("A", l);
	r.Start();
	r.Next();
	l.insert(l.begin(), Show(3));
	r.e.SetList("A", l);
	CHECK(r.e.Step() == 2); /* the same action, one place further */
	l.erase(l.begin(), l.begin() + 2);
	r.e.SetList("A", l);
	CHECK(r.e.Step() == 1);
	r.e.SetList("A", {});
	CHECK(r.e.Step() == 0 && !r.e.CanNext());

	r.e.SetList("A", {Show(1), Show(2)});
	r.e.Next(r.now += 1000);
	r.e.Next(r.now += 20);
	CHECK(r.e.Step() == 1);

	r.e.Deactivate();
	r.Next();
	CHECK(r.e.Step() == 0 && !r.e.Active());
}

int main()
{
	ForwardAndBack();
	Values();
	Timing();
	MediaEnd();
	Scenes();
	GoToWithOthers();
	AutomaticScene();
	Loops();
	ManualAndMissing();
	Jumps();
	EditAndBounce();
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
