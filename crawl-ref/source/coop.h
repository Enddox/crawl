/**
 * @file
 * @brief Co-op helpers: second player setup and partner start placement.
**/

#pragma once

#include "coord-def.h"
#include "newgame-def.h"

bool coop_tile_is_free(const coord_def &p);

// Finds a free tile near origin (ring by ring, radius 1..8). Returns
// coord_def(-1, -1) if none is found or origin is out of bounds.
coord_def coop_find_start_tile(const coord_def &origin);

// Creates the second player (slot 1) from the host's character choices,
// places it next to player 0 and resets the turn scheduler for 2 players.
void setup_coop_partner(const newgame_def &ng);
