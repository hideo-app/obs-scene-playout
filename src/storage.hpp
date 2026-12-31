// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include "playout-model.hpp"

#include <obs.h>
#include <unordered_map>

/* The lists are saved in the scene collection, by scene UUID */
void SaveLists(obs_data_t *collection, const std::unordered_map<std::string, playout::List> &lists);
std::unordered_map<std::string, playout::List> LoadLists(obs_data_t *collection);
