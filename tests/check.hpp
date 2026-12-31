// SPDX-License-Identifier: MIT
// Scene Playout - OBS Studio plugin
// Copyright (C) 2026 Gabriele C.

#pragma once

#include <cstdio>

static int fails = 0;
#define CHECK(cond)                                                            \
	do {                                                                   \
		if (!(cond)) {                                                 \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			fails++;                                               \
		}                                                              \
	} while (0)
#define CHECK_NEAR(a, b, tol)                                                                       \
	do {                                                                                        \
		const double va = (double)(a), vb = (double)(b);                                    \
		if (!(va >= vb - (tol) && va <= vb + (tol))) {                                      \
			printf("FAIL %s:%d: %s = %g, expected %g\n", __FILE__, __LINE__, #a, va, vb); \
			fails++;                                                                    \
		}                                                                                   \
	} while (0)
