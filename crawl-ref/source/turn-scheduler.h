/**
 * @file
 * @brief Initiative-based turn scheduling for co-op players and monsters.
 *
 * Tracks the shared world clock, when each player is next able to act, and
 * which monsters have accumulated enough energy to act, and decides which
 * actor goes next. Pure logic: no engine globals.
**/

#pragma once

#include <vector>

struct scheduled_actor
{
    enum actor_kind { PLAYER, MONSTER, NONE };

    actor_kind kind;
    int id;       // player slot, or monster mid for MONSTER
    int ready_at; // world time (auts) at which the actor became ready
    int energy;   // monster energy at scheduling time (0 for players)

    scheduled_actor() : kind(NONE), id(-1), ready_at(0), energy(0) {}
    scheduled_actor(actor_kind k, int i, int r, int e)
        : kind(k), id(i), ready_at(r), energy(e) {}
};

class TurnScheduler
{
public:
    static constexpr int ENERGY_THRESHOLD = 80;

    void reset(int player_count);

    int world_time() const { return m_world_time; }
    int last_duration() const { return m_last_duration; }
    int player_count() const { return (int)m_player_ready_at.size(); }
    int player_ready_at(int slot) const;

    // Player `slot` acted for `duration` auts starting at the current world
    // time: advances the clock and marks the player ready at the new time.
    void advance_after_player_action(int slot, int duration);

    // Monsters that reached ENERGY_THRESHOLD during the last clock advance.
    void note_monster_ready(int mid, int ready_at, int energy);
    void update_monster_energy(int mid, int energy);
    void forget_monster(int mid);
    void clear_monsters();

    // Next actor by initiative: earliest ready_at first; on ties monsters
    // before players, monsters by energy desc then mid asc, players by slot.
    // Returns a NONE actor when nobody is ready.
    scheduled_actor next_actor() const;

    // World time inside [interval_start, interval_start + duration] at which
    // a monster with energy_before (< ENERGY_THRESHOLD) and speed reaches the
    // threshold, or -1 if it does not reach it within the interval.
    static int crossing_time(int interval_start, int energy_before, int speed,
                             int duration);

private:
    struct ready_monster
    {
        int mid;
        int ready_at;
        int energy;
    };

    int m_world_time = 0;
    int m_last_duration = 0;
    std::vector<int> m_player_ready_at;
    std::vector<ready_monster> m_monsters;
};
