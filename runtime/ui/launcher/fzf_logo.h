// The port's own mark, "FZF" in slanted bars, as convex quads in a unit box (x to the right, y down); tools/build/icon.py
// draws the icon from the same numbers. Nothing of it comes from the game.
#pragma once

#define FZF_W 0.64f       // a letter's width, its height being 1
#define FZF_T 0.21f       // a bar's thickness
#define FZF_GAP 0.13f     // between letters
#define FZF_SLANT 0.24f   // how far the top leans right of the bottom
#define FZF_ADVANCE (FZF_W + FZF_GAP)
#define FZF_WIDTH (3 * FZF_W + 2 * FZF_GAP + FZF_SLANT)

typedef struct { int letter; float x[4], y[4]; } FzfQuad;   // before the slant; clockwise from the top left

static const FzfQuad kFzf[] = {
    {0, {0, FZF_W, FZF_W, 0}, {0, 0, FZF_T, FZF_T}},
    {0, {0, FZF_T, FZF_T, 0}, {FZF_T, FZF_T, 1, 1}},
    {0, {FZF_T, FZF_W * 0.84f, FZF_W * 0.84f, FZF_T}, {0.42f, 0.42f, 0.61f, 0.61f}},
    {1, {0, FZF_W, FZF_W, 0}, {0, 0, FZF_T, FZF_T}},
    {1, {FZF_W - 0.29f, FZF_W, 0.29f, 0}, {FZF_T, FZF_T, 1 - FZF_T, 1 - FZF_T}},
    {1, {0, FZF_W, FZF_W, 0}, {1 - FZF_T, 1 - FZF_T, 1, 1}},
    {2, {0, FZF_W, FZF_W, 0}, {0, 0, FZF_T, FZF_T}},
    {2, {0, FZF_T, FZF_T, 0}, {FZF_T, FZF_T, 1, 1}},
    {2, {FZF_T, FZF_W * 0.84f, FZF_W * 0.84f, FZF_T}, {0.42f, 0.42f, 0.61f, 0.61f}},
};
