#include "AppHdr.h"

#include "turn-scheduler.h"

#include "catch_amalgamated.hpp"

TEST_CASE("scheduler reset leaves both players ready at time 0", "[scheduler]")
{
    TurnScheduler s;
    s.reset(2);
    REQUIRE(s.world_time() == 0);
    REQUIRE(s.last_duration() == 0);
    REQUIRE(s.player_count() == 2);
    REQUIRE(s.player_ready_at(0) == 0);
    REQUIRE(s.player_ready_at(1) == 0);
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 0);
}

TEST_CASE("players are chosen by readiness after advancing time", "[scheduler]")
{
    TurnScheduler s;
    s.reset(2);
    s.advance_after_player_action(0, 10);
    REQUIRE(s.world_time() == 10);
    REQUIRE(s.last_duration() == 10);
    REQUIRE(s.player_ready_at(0) == 10);
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 1);
    REQUIRE(a.ready_at == 0);
    s.advance_after_player_action(1, 10);
    REQUIRE(s.world_time() == 20);
    REQUIRE(s.player_ready_at(1) == 20);
    a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 0);
    REQUIRE(a.ready_at == 10);
}

TEST_CASE("a slow action lets the other player catch up", "[scheduler]")
{
    TurnScheduler s;
    s.reset(2);
    s.advance_after_player_action(0, 15);
    s.advance_after_player_action(1, 10);
    REQUIRE(s.world_time() == 25);
    REQUIRE(s.player_ready_at(0) == 15);
    REQUIRE(s.player_ready_at(1) == 25);
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 0);
    REQUIRE(a.ready_at == 15);
}

TEST_CASE("crossing_time computes when monster energy reaches the threshold", "[scheduler]")
{
    REQUIRE(TurnScheduler::crossing_time(0, 70, 10, 10) == 10);
    REQUIRE(TurnScheduler::crossing_time(0, 75, 10, 30) == 5);
    REQUIRE(TurnScheduler::crossing_time(0, 70, 5, 40) == 20);
    REQUIRE(TurnScheduler::crossing_time(0, 70, 20, 10) == 5);
    REQUIRE(TurnScheduler::crossing_time(100, 79, 10, 1) == 101);
    REQUIRE(TurnScheduler::crossing_time(0, 70, 10, 5) == -1);
    REQUIRE(TurnScheduler::crossing_time(0, 70, 0, 100) == -1);
}

TEST_CASE("ready monsters act before the player who just acted on equal readiness", "[scheduler]")
{
    TurnScheduler s;
    s.reset(1);
    s.advance_after_player_action(0, 10);
    s.note_monster_ready(42, 10, 80);
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::MONSTER);
    REQUIRE(a.id == 42);
    REQUIRE(a.energy == 80);
    s.update_monster_energy(42, 80);
    REQUIRE(s.next_actor().kind == scheduled_actor::MONSTER);
    s.update_monster_energy(42, 70);
    a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 0);
}

TEST_CASE("initiative order between monsters, waiting player and acting player", "[scheduler]")
{
    TurnScheduler s;
    s.reset(2);
    s.advance_after_player_action(0, 10);
    s.note_monster_ready(7, 10, 80);
    s.note_monster_ready(3, 10, 90);
    s.note_monster_ready(5, 10, 90);
    // Player 1 has been ready since 0, before any monster became ready at 10.
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 1);
    s.advance_after_player_action(1, 10);
    // Same ready_at and energy: lower mid first.
    a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::MONSTER);
    REQUIRE(a.id == 3);
    s.update_monster_energy(3, 70);
    a = s.next_actor();
    REQUIRE(a.id == 5);
    s.update_monster_energy(5, 70);
    a = s.next_actor();
    REQUIRE(a.id == 7);
    s.update_monster_energy(7, 70);
    a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(a.id == 0);
    REQUIRE(a.ready_at == 10);
}

TEST_CASE("forget_monster and clear_monsters remove ready monsters", "[scheduler]")
{
    TurnScheduler s;
    s.reset(1);
    s.note_monster_ready(9, 0, 85);
    s.forget_monster(9);
    REQUIRE(s.next_actor().kind == scheduled_actor::PLAYER);
    s.note_monster_ready(9, 0, 85);
    s.note_monster_ready(10, 0, 90);
    s.clear_monsters();
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::PLAYER);
    REQUIRE(s.world_time() == 0);
}

TEST_CASE("re-noting a monster updates its readiness and energy", "[scheduler]")
{
    TurnScheduler s;
    s.reset(1);
    s.advance_after_player_action(0, 10);
    s.note_monster_ready(4, 10, 80);
    s.note_monster_ready(4, 10, 95);
    scheduled_actor a = s.next_actor();
    REQUIRE(a.kind == scheduled_actor::MONSTER);
    REQUIRE(a.id == 4);
    REQUIRE(a.energy == 95);
    s.note_monster_ready(4, 5, 95);
    s.note_monster_ready(6, 7, 85);
    a = s.next_actor();
    REQUIRE(a.id == 4);
    REQUIRE(a.ready_at == 5);
}
