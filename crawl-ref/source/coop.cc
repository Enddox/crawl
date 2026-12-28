#include "AppHdr.h"

#include "coop.h"

#include "coordit.h"
#include "dungeon.h"
#include "env.h"
#include "message.h"
#include "mon-util.h"
#include "ng-setup.h"
#include "options.h"
#include "player.h"
#include "state.h"
#include "terrain.h"
#include "unwind.h"

bool coop_tile_is_free(const coord_def &p)
{
    if (!in_bounds(p))
        return false;
    if (actor_at(p) || monster_at(p))
        return false;
    return feat_has_solid_floor(env.grid(p));
}

coord_def coop_find_start_tile(const coord_def &origin)
{
    if (!in_bounds(origin))
        return coord_def(-1, -1);

    for (int radius = 1; radius <= 8; ++radius)
    {
        for (radius_iterator ri(origin, radius, C_SQUARE); ri; ++ri)
        {
            if (grid_distance(origin, *ri) != radius)
                continue;
            if (coop_tile_is_free(*ri))
                return *ri;
        }
    }
    return coord_def(-1, -1);
}

void setup_coop_partner(const newgame_def &ng)
{
    const coord_def spot = coop_find_start_tile(players[0].pos());
    if (!in_bounds(spot))
    {
        mpr("No room for a co-op partner; continuing alone.");
        return;
    }

    newgame_def ng2 = ng;
    ng2.name = "Ally";
    if (ng2.name == ng.name)
        ng2.name = "Companion";

    {
        ScopedActivePlayer ctx(1);
        unwind_bool no_save(Options.no_save, true);
        players[1] = player();
        setup_game(ng2, false);
        you.set_position(spot);
    }

    crawl_state.turn_scheduler.reset(2);
    mprf("%s joins you as your co-op partner!", players[1].your_name.c_str());
}
