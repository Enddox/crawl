#include "AppHdr.h"

#include "coop.h"
#include "coord.h"
#include "coordit.h"
#include "player.h"
#include "state.h"
#include "terrain.h"

#include "catch_amalgamated.hpp"

TEST_CASE("active player starts at slot 0", "[coop]")
{
    REQUIRE(active_player == 0);
    REQUIRE(&you == &players[0]);
}

TEST_CASE("ScopedActivePlayer switches context and restores it", "[coop]")
{
    player *const slot0 = &you;
    REQUIRE(slot0 == &players[0]);
    {
        ScopedActivePlayer p1(1);
        REQUIRE(&you == &players[1]);
        {
            ScopedActivePlayer back(0);
            REQUIRE(&you == &players[0]);
        }
        REQUIRE(&you == &players[1]);
    }
    REQUIRE(&you == slot0);
    REQUIRE(active_player == 0);
}

TEST_CASE("player state is stored per slot", "[coop]")
{
    const int saved0 = players[0].gold;
    const int saved1 = players[1].gold;
    players[0].gold = 11;
    players[1].gold = 22;
    REQUIRE(you.gold == 11);
    {
        ScopedActivePlayer p1(1);
        REQUIRE(you.gold == 22);
        you.gold = 33;
    }
    REQUIRE(players[1].gold == 33);
    REQUIRE(you.gold == 11);
    players[0].gold = saved0;
    players[1].gold = saved1;
}

TEST_CASE("every player slot is a player regardless of active context", "[coop]")
{
    REQUIRE(players[0].is_player());
    REQUIRE(players[1].is_player());
    REQUIRE(players[1].as_player() == &players[1]);
}

TEST_CASE("actor_at finds every scheduled player, not only the active one", "[coop]")
{
    const coord_def saved0 = players[0].pos();
    const coord_def saved1 = players[1].pos();
    players[0].set_position(coord_def(11, 11));
    players[1].set_position(coord_def(12, 12));
    crawl_state.turn_scheduler.reset(2);

    REQUIRE(actor_at(coord_def(11, 11)) == &players[0]);
    REQUIRE(actor_at(coord_def(12, 12)) == &players[1]);

    crawl_state.turn_scheduler.reset(0);
    REQUIRE(actor_at(coord_def(11, 11)) == &players[0]);

    players[0].set_position(saved0);
    players[1].set_position(saved1);
    crawl_state.turn_scheduler.reset(0);
}

TEST_CASE("coop_find_start_tile without a dungeon returns no tile", "[coop]")
{
    REQUIRE(!in_bounds(coop_find_start_tile(coord_def(-100, -100))));
}
