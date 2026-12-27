# Coop M2a: planificador de turnos por iniciativa — Plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Introducir el planificador de turnos por iniciativa (`TurnScheduler`) y hacer que el motor lo use para los monstruos sin cambiar el comportamiento del modo de un jugador.

**Architecture:** `TurnScheduler` es un módulo C++ puro (sin globals del motor) que lleva el reloj del mundo, la disponibilidad (`ready_at`) de cada jugador y la de los monstruos que cruzan el umbral de energía. `handle_monsters()` se parte en `monster_tick(duration)` (ganancia de energía y procesos por turno de todos los monstruos, que avisa al planificador de quién quedó listo) y `run_ready_monsters()` (hace actuar a los monstruos listos en orden de iniciativa hasta que el siguiente actor es un jugador). Con un solo jugador el resultado es el mismo que el bucle de cola actual.

**Tech Stack:** C++ (motor DCSS), Catch2, GNU Make, MSYS2/MinGW-w64 (`make TILES=y`), build de escritorio.

**Spec:** `docs/superpowers/specs/2026-12-27-coop-dos-jugadores-design.md` (secciones 5.2 y 6, hito M2).

## Global Constraints

- El modo de un jugador debe comportarse igual que antes; no se cambia el formato de guardado.
- Trabajo en `Enddox/crawl`, rama `coop-online`. Commits en inglés, uno por tarea. Nunca push a `upstream`.
- Build/tests en shell MSYS2 MinGW64 con `/mingw64/bin` en el PATH, desde `crawl-ref/source`: `make -j"$(nproc)" TILES=y` y `make -j"$(nproc)" TILES=y catch2-tests`.
- Working copy en LF (`core.autocrlf=false`); existe `util/release_ver` con `0.36-a0` (ignorado por git) y `crawl.exe` compilado.
- Los cambios en `contrib/` que deja el build no se stagean nunca.

## Review Focus

- Un monstruo que entra en la cola por un efecto (`queue_monster_for_action`) debe actuar en la misma ronda, no quedarse fuera hasta el turno siguiente. Test en Task 1 + integración en Task 2.
- Un monstruo cuya energía cambia entre que se le anota como listo y le toca actuar no debe actuar con la energía vieja (equivalente a la comprobación `oldspeed == mon->speed_increment` del bucle actual). Test en Task 1.
- Monstruo muerto o invalidado mientras estaba listo: se olvida sin abortar. Test en Task 1.
- Desempates de iniciativa: mismo `ready_at` → primero monstruos (más energía primero, luego menor `mid`), luego jugadores por slot; un jugador que lleva esperando desde antes que los monstruos pasa antes que ellos. Tests en Task 1.
- Equivalencia con un jugador: tras cada acción se tickean todos los monstruos, actúan todos los listos y recién entonces se vuelve a pedir entrada; los tests Catch2 existentes y una partida manual con combate deben seguir funcionando. Verificación en Task 3.

---

### Task 1: Módulo `TurnScheduler` con tests unitarios

**Files:**
- Create: `crawl-ref/source/turn-scheduler.h`
- Create: `crawl-ref/source/turn-scheduler.cc`
- Create: `crawl-ref/source/catch2-tests/test_turn_scheduler.cc`
- Modify: `crawl-ref/source/Makefile.obj` (añadir `turn-scheduler.o \` a `OBJECTS` entre `travel.o \` y `tutorial.o \`; añadir `catch2-tests/test_turn_scheduler.o \` a `TEST_OBJECTS` en orden alfabético, después de `catch2-tests/test_tilecell.o \`).

**Interfaces:**
- Consumes: nada.
- Produces (en `turn-scheduler.h`):
  - `struct scheduled_actor { enum actor_kind { PLAYER, MONSTER, NONE } kind = NONE; int id = -1; int ready_at = 0; int energy = 0; };`
  - `class TurnScheduler` con:
    - `static constexpr int ENERGY_THRESHOLD = 80;`
    - `void reset(int player_count);`
    - `int world_time() const;` `int last_duration() const;` `int player_count() const;`
    - `int player_ready_at(int slot) const;`
    - `void advance_after_player_action(int slot, int duration);`
    - `void note_monster_ready(int mid, int ready_at, int energy);`
    - `void update_monster_energy(int mid, int energy);` (si `energy < ENERGY_THRESHOLD`, lo olvida)
    - `void forget_monster(int mid);` `void clear_monsters();`
    - `scheduled_actor next_actor() const;`
    - `static int crossing_time(int interval_start, int energy_before, int speed, int duration);`

- [ ] **Step 1: Escribir el test que falla**

Crear `crawl-ref/source/catch2-tests/test_turn_scheduler.cc`:

```cpp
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
```

- [ ] **Step 2: Ejecutar el test y verificar que falla**

```bash
cd "/c/Users/Aleja/Documents/Default Project/crawl/crawl-ref/source"
make -j"$(nproc)" TILES=y catch2-tests-executable
```

Expected: error de compilación porque no existe `turn-scheduler.h`.

- [ ] **Step 3: Implementar `turn-scheduler.h` y `turn-scheduler.cc`**

`turn-scheduler.h`: declaraciones del bloque Interfaces. `turn-scheduler.cc`:

- `reset(n)`: `m_world_time = 0; m_last_duration = 0; m_player_ready_at.assign(n, 0); m_monsters.clear();`
- `advance_after_player_action(slot, duration)`: `m_world_time += duration; m_last_duration = duration; m_player_ready_at.at(slot) = m_world_time;`
- `note_monster_ready(mid, ready_at, energy)`: si ya existe ese `mid`, sobrescribe `ready_at` y `energy`; si no, lo añade.
- `update_monster_energy(mid, energy)`: si `energy < ENERGY_THRESHOLD`, `forget_monster(mid)`; si no, actualiza su energía.
- `forget_monster(mid)`: borra la entrada con ese `mid` si existe. `clear_monsters()`: `m_monsters.clear()`.
- `crossing_time(t0, energy_before, speed, duration)`: si `speed <= 0` o `energy_before >= ENERGY_THRESHOLD` → `-1`; `need = ENERGY_THRESHOLD - energy_before; ticks = (need * 10 + speed - 1) / speed;` si `ticks > duration` → `-1`; si no, `t0 + ticks`.
- `next_actor()`: candidatos = jugadores con `player_ready_at(i) <= m_world_time` y todas las entradas de `m_monsters`. Elige el mínimo según: (1) `ready_at` ascendente; (2) a igualdad, `MONSTER` antes que `PLAYER`; (3) entre monstruos, `energy` descendente y luego `id` ascendente; (4) entre jugadores, `id` ascendente. Devuelve `scheduled_actor{NONE, -1, 0, 0}` si no hay candidatos.
- `player_ready_at(slot)` usa `.at(slot)`.

- [ ] **Step 4: Ejecutar los tests y verificar que pasan**

```bash
make -j"$(nproc)" TILES=y catch2-tests
```

Expected: PASS; `./catch2-tests-executable "[scheduler]"` muestra 7 casos en verde.

- [ ] **Step 5: Commit**

```bash
git add -- crawl-ref/source/turn-scheduler.h crawl-ref/source/turn-scheduler.cc \
  crawl-ref/source/catch2-tests/test_turn_scheduler.cc crawl-ref/source/Makefile.obj
git commit -m "Add initiative-based TurnScheduler with unit tests"
```

---

### Task 2: Partir `handle_monsters()` en tick + acciones y conectarlo al planificador

**Files:**
- Modify: `crawl-ref/source/state.h` (incluir `turn-scheduler.h` y añadir `TurnScheduler turn_scheduler;` a `struct game_state`).
- Modify: `crawl-ref/source/mon-act.h` (declarar `void monster_tick(int duration);`, `void run_ready_monsters();`, `bool monster_acts(int mid, int expected_energy, int duration);`).
- Modify: `crawl-ref/source/mon-act.cc`.

**Interfaces:**
- Consumes: `TurnScheduler` de Task 1 (`crawl_state.turn_scheduler`).
- Produces: `monster_tick(int duration)`, `run_ready_monsters()`, `monster_acts(int mid, int expected_energy, int duration)`; `queue_monster_for_action(monster*)` pasa a anotar al monstruo en el planificador; `handle_monsters(bool with_noise)` mantiene su firma y su comportamiento externo.

- [ ] **Step 1: Pasar la duración a las funciones por monstruo**

En `mon-act.cc`:
- `_monster_add_energy(monster& mons)` → `_monster_add_energy(monster& mons, int duration)`; usa `div_rand_round(mons.speed * duration, 10)`.
- `_pre_monster_move(monster& mons)` → `_pre_monster_move(monster& mons, int duration)`; sustituir sus tres usos de `you.time_taken` (líneas ~1808, ~1868, ~1881) por `duration` y llamar a `_monster_add_energy(mons, duration)`.
- `_ancient_zyme_sicken(monster* mons)` → `_ancient_zyme_sicken(monster* mons, int duration)`; sustituir sus dos `you.time_taken` (líneas ~2646 y ~2657) por `duration`.
- `_post_monster_move(monster* mons)` → `_post_monster_move(monster* mons, int duration)`; llamar a `_ancient_zyme_sicken(mons, duration)`.

- [ ] **Step 2: Escribir `monster_tick`, `monster_acts` y `run_ready_monsters`**

- `void monster_tick(int duration)`: `crawl_state.turn_scheduler.clear_monsters();` y `const int t0 = crawl_state.turn_scheduler.world_time() - duration;`. Para cada monstruo (`for (monster_iterator mi; mi; ++mi)`):
  - `monster &mons = **mi; const int energy_before = mons.speed_increment;`
  - `_pre_monster_move(mons, duration);`
  - si `!invalid_monster(mons) && mons.alive() && mons.has_action_energy()`: `int ready_at = energy_before >= TurnScheduler::ENERGY_THRESHOLD ? t0 : TurnScheduler::crossing_time(t0, energy_before, mons.speed, duration);` y `crawl_state.turn_scheduler.note_monster_ready(mons.mid, ready_at, mons.speed_increment);`
  - `fire_final_effects();`
- `bool monster_acts(int mid, int expected_energy, int duration)`: `monster *mon = monster_by_mid(mid);` si `!mon || invalid_monster(mon) || !mon->alive() || !mon->has_action_energy()` → `return false;`. `_update_monster_attitude(mon);` si `mon->speed_increment == expected_energy`: `handle_monster_move(mon); _post_monster_move(mon, duration); fire_final_effects();`. `return true;`
- `void run_ready_monsters()`: `scheduled_actor actor = crawl_state.turn_scheduler.next_actor();` y bucle `while (actor.kind == scheduled_actor::MONSTER)` que al final de cada vuelta hace `actor = crawl_state.turn_scheduler.next_actor();` (con un contador `tries` que llama a `die(...)` si pasa de 32767):
  - `monster *mon = monster_by_mid(actor.id);`
  - `const int duration = crawl_state.turn_scheduler.last_duration();`
  - `const bool valid = monster_acts(actor.id, actor.energy, duration);`
  - si `!valid || invalid_monster(mon) || !mon->alive() || !mon->has_action_energy()` → `crawl_state.turn_scheduler.forget_monster(actor.id);` si no, `crawl_state.turn_scheduler.update_monster_energy(actor.id, mon->speed_increment);`
  - si `you.banished`: `you.clear_beholders(); you.clear_fearmongers(); you.stop_constricting_all(); you.stop_being_constricted(); crawl_state.turn_scheduler.clear_monsters(); break;` (igual que el bucle actual).
- `queue_monster_for_action(monster* mons)`: si `!invalid_monster(mons) && mons->alive()`, `crawl_state.turn_scheduler.note_monster_ready(mons->mid, crawl_state.turn_scheduler.world_time(), mons->speed_increment);`. Borrar la variable global `monster_queue`.
- `handle_monsters(bool with_noise)`:
  ```cpp
  void handle_monsters(bool with_noise)
  {
      if (crawl_state.turn_scheduler.player_count() == 0)
          crawl_state.turn_scheduler.reset(1);
      const int duration = you.time_taken;
      crawl_state.turn_scheduler.advance_after_player_action(0, duration);
      monster_tick(duration);
      run_ready_monsters();
      if (with_noise)
          apply_noises();
  }
  ```

- [ ] **Step 3: Añadir el planificador a `game_state`**

En `state.h`: `#include "turn-scheduler.h"` y, dentro de `struct game_state`, un miembro `TurnScheduler turn_scheduler;` (junto a los demás campos, en la zona pública).

- [ ] **Step 4: Compilar y ejecutar la suite**

```bash
make -j"$(nproc)" TILES=y catch2-tests-executable
make -j"$(nproc)" TILES=y
```

Expected: sin errores de compilación y `./catch2-tests-executable` en verde (72+ casos).

- [ ] **Step 5: Commit**

```bash
git add -- crawl-ref/source/state.h crawl-ref/source/mon-act.h crawl-ref/source/mon-act.cc
git commit -m "Run monsters through the initiative scheduler"
```

---

### Task 3: Verificación de equivalencia y cierre

**Files:** ninguno de código.

**Interfaces:**
- Consumes: `crawl.exe` y la suite Catch2 de Task 2.
- Produces: evidencia de que el single-player no cambia; rama subida al fork.

- [ ] **Step 1: Suite completa**

```bash
cd "/c/Users/Aleja/Documents/Default Project/crawl/crawl-ref/source"
make -j"$(nproc)" TILES=y catch2-tests
```

Expected: todo en verde (los 7 casos `[scheduler]`, los 4 `[coop]` y el resto).

- [ ] **Step 2: Partida manual con combate**

Ejecutar `./crawl.exe`, empezar una partida y jugar unos turnos con monstruos: dejar que se acerquen y ataquen, atacarlos, bajar una escalera, esperar (`s` o `.`) y descansar. Expected: los monstruos se mueven y atacan con la frecuencia de siempre (un monstruo normal actúa una vez por turno; los rápidos varias), sin bloqueos ni cuelgues.

- [ ] **Step 3: Revisar diff y subir**

```bash
git status -s -- ':!crawl-ref/source/contrib'
git log --oneline origin/coop-online..HEAD
git push origin coop-online
```

Expected: solo los archivos de Tasks 1–2; `coop-online` actualizada en el fork.
