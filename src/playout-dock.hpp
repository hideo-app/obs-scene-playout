// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <QTimer>
#include <QWidget>

namespace playout {
class Engine;
}
class QComboBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QToolButton;

/* What the dock and the hotkeys can ask for (plugin-main.cpp) */
namespace sp {
playout::Engine &GetEngine();
void Next();
void Back();
void JumpTo(int step);
void SetActive(bool active);
/* Edits are part of the scene collection */
void SetList(const std::string &scene, playout::List list);
} // namespace sp

class PlayoutDock : public QWidget {
public:
	explicit PlayoutDock(QWidget *parent = nullptr);

	/* Later, once for many changes */
	void Refresh();
	/* Shows the list of the scene on air (or in the preview, when not active) */
	void Follow();
	void ApplyTheme();

private:
	void RefreshNow();
	void RefreshScenes();
	void RefreshList();
	void RefreshState();
	void Add(playout::ActionType type);
	void Edit(int row);
	void Remove();
	void Duplicate();
	void Move(int by);
	void MoveTo(int row);
	void Menu(const QPoint &at);
	std::vector<int> SelectedRows() const;
	void Commit(playout::List list, const std::string &select);

	std::string shown; /* scene in the list */
	bool filling = false;

	QToolButton *activeButton;
	QComboBox *scenes;
	QListWidget *list;
	QToolButton *add, *edit, *remove, *up, *down;
	QLabel *hint, *position, *caption, *upcoming;
	QProgressBar *progress;
	QPushButton *back, *next;
	QToolButton *restart;
	QTimer later, regular;
};
