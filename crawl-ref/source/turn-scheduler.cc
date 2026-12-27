#include "turn-scheduler.h"

constexpr int TurnScheduler::ENERGY_THRESHOLD;

void TurnScheduler::reset(int player_count)
{
    m_world_time = 0;
    m_last_duration = 0;
    m_player_ready_at.assign(player_count, 0);
    m_monsters.clear();
}

int TurnScheduler::player_ready_at(int slot) const
{
    return m_player_ready_at.at(slot);
}

void TurnScheduler::advance_after_player_action(int slot, int duration)
{
    m_world_time += duration;
    m_last_duration = duration;
    m_player_ready_at.at(slot) = m_world_time;
}

void TurnScheduler::note_monster_ready(int mid, int ready_at, int energy)
{
    for (auto &m : m_monsters)
    {
        if (m.mid == mid)
        {
            m.ready_at = ready_at;
            m.energy = energy;
            return;
        }
    }
    m_monsters.push_back({mid, ready_at, energy});
}

void TurnScheduler::update_monster_energy(int mid, int energy)
{
    if (energy < ENERGY_THRESHOLD)
    {
        forget_monster(mid);
        return;
    }
    for (auto &m : m_monsters)
    {
        if (m.mid == mid)
        {
            m.energy = energy;
            return;
        }
    }
}

void TurnScheduler::forget_monster(int mid)
{
    for (std::size_t i = 0; i < m_monsters.size(); ++i)
    {
        if (m_monsters[i].mid == mid)
        {
            m_monsters.erase(m_monsters.begin() + i);
            return;
        }
    }
}

void TurnScheduler::clear_monsters()
{
    m_monsters.clear();
}

int TurnScheduler::crossing_time(int interval_start, int energy_before,
                                 int speed, int duration)
{
    if (speed <= 0 || energy_before >= ENERGY_THRESHOLD)
        return -1;
    const int need = ENERGY_THRESHOLD - energy_before;
    const int ticks = (need * 10 + speed - 1) / speed;
    if (ticks > duration)
        return -1;
    return interval_start + ticks;
}

static bool _better_actor(const scheduled_actor &a, const scheduled_actor &b)
{
    if (a.ready_at != b.ready_at)
        return a.ready_at < b.ready_at;
    if (a.kind != b.kind)
        return a.kind == scheduled_actor::MONSTER;
    if (a.kind == scheduled_actor::MONSTER && a.energy != b.energy)
        return a.energy > b.energy;
    return a.id < b.id;
}

scheduled_actor TurnScheduler::next_actor() const
{
    scheduled_actor best;
    bool have = false;

    for (int slot = 0; slot < (int)m_player_ready_at.size(); ++slot)
    {
        if (m_player_ready_at[slot] > m_world_time)
            continue;
        const scheduled_actor cand(scheduled_actor::PLAYER, slot,
                                   m_player_ready_at[slot], 0);
        if (!have || _better_actor(cand, best))
        {
            best = cand;
            have = true;
        }
    }

    for (const auto &m : m_monsters)
    {
        const scheduled_actor cand(scheduled_actor::MONSTER, m.mid,
                                   m.ready_at, m.energy);
        if (!have || _better_actor(cand, best))
        {
            best = cand;
            have = true;
        }
    }

    return best;
}
