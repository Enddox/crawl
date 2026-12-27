# Coop M2b: bucle de turnos por iniciativa y tick de todos los jugadores — Plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Hacer que el bucle principal pregunte al planificador qué jugador actúa y que `world_reacts()` actualice a todos los jugadores del planificador, sin cambiar nada con un solo jugador.

**Architecture:** `player_reacts()` recibe la duración (`duration`) en vez de leer `you.time_taken`, y `world_reacts()` lo llama una vez por cada jugador en juego, cada uno bajo su `ScopedActivePlayer`. El bucle `while (true) _input();` de `main.cc` activa antes de cada `_input()` al jugador que el planificador marca como siguiente actor (`next_actor()`), cambiando `active_player` y redibujando cuando cambia. Con un jugador, el planificador siempre devuelve el slot 0 y el comportamiento es el actual. El segundo personaje en partida, los monstruos con dos objetivos y la red van en los planes siguientes.

**Tech Stack:** C++ (motor DCSS), Catch2, GNU Make, MSYS2/MinGW-w64 (`make TILES=y`).

**Spec:** `docs/superpowers/specs/2026-12-27-coop-dos-jugadores-design.md` (secciones 5.1, 5.2 y 6).

## Global Constraints

- El modo de un jugador debe comportarse igual que antes; no se cambia el formato de guardado.
- Trabajo en `Enddox/crawl`, rama `coop-online`. Commits en inglés, uno por tarea. Nunca push a `upstream`.
- Build/tests en shell MSYS2 MinGW64 con `/mingw64/bin` en el PATH, desde `crawl-ref/source`: `make -j"$(nproc)" TILES=y` y `make -j"$(nproc)" TILES=y catch2-tests`. Existe `util/release_ver` con `0.36-a0` (ignorado por git).
- Los cambios en `contrib/` que deja el build no se stagean nunca. No dejar `crawl.exe` abierto durante el enlazado.

## Review Focus

- Primer `world_reacts()` de la partida: el planificador todavía puede tener 0 jugadores porque `handle_monsters()` lo inicializa más tarde; el tick de jugadores debe seguir ejecutándose para el slot 0. Verificación: suite Catch2 + partida manual en Task 1.
- Un `_input()` que vuelve sin gastar turno (movimiento de ratón, grabación de macro) no debe cambiar de jugador activo. Revisión en Task 2 (solo se cambia si `next_actor()` devuelve otro slot).
- Cambiar de jugador activo debe refrescar la vista y la pantalla (ventana de tiles) para que se vea la vista del nuevo jugador, no la del anterior. Revisión en Task 2 + prueba manual con dos jugadores en Task 3.
- `player_reacts(duration)` no debe usar `you.time_taken` en su cuerpo (la duración es la del turno transcurrido, no la del último turno del jugador que se tickea). Revisión en Task 1.
- El resto de `world_reacts()` sigue usando el jugador que acaba de actuar (`you.time_taken`, `you.banished`, etc.); no se cambia su orden. Verificación con la suite y partida manual.

---

### Task 1: `player_reacts(duration)` y tick de todos los jugadores

**Files:**
- Modify: `crawl-ref/source/player-reacts.h` (firma de `player_reacts`).
- Modify: `crawl-ref/source/player-reacts.cc` (`player_reacts(int duration)` y usos de `you.time_taken` dentro de esa función).
- Modify: `crawl-ref/source/main.cc` (`world_reacts()` y helper `_tick_players`).

**Interfaces:**
- Consumes: `TurnScheduler` en `crawl_state.turn_scheduler` (M2a), `ScopedActivePlayer` (M1).
- Produces: `void player_reacts(int duration);` y `static void _tick_players(int duration);` en `main.cc`.

- [ ] **Step 1: Cambiar la firma y el cuerpo de `player_reacts`**

En `player-reacts.h`: `void player_reacts();` → `void player_reacts(int duration);`.

En `player-reacts.cc`, en la función `player_reacts` (línea ~1423): cambiar la firma a `void player_reacts(int duration)` y sustituir por `duration` todos los usos de `you.time_taken` dentro de esa función (los de las líneas ~1441, 1443, 1445, 1473, 1484, 1486 y 1507; no tocar los `you.time_taken` de otras funciones del archivo). Los helpers que ya reciben el tiempo (`_handle_fugue`, `_regenerate_hp_and_mp`, `handle_player_poison`, etc.) siguen recibiendo el valor: pásales `duration`.

- [ ] **Step 2: Tickear a todos los jugadores en `world_reacts()`**

En `main.cc`, justo antes de `void world_reacts()` (línea ~2582), añadir:

```cpp
static void _tick_players(int duration)
{
    const int count = std::max(1, crawl_state.turn_scheduler.player_count());
    for (int slot = 0; slot < count && slot < MAX_PLAYERS; ++slot)
    {
        ScopedActivePlayer ctx(slot);
        player_reacts(duration);
    }
}
```

En `world_reacts()`:
- Al principio de la función (antes de cualquier cambio), capturar `const int duration = you.time_taken;`.
- Sustituir `player_reacts();` (línea ~2630) por `_tick_players(duration);`.
- No tocar el resto del orden de `world_reacts()` (los demás usos de `you.time_taken` siguen siendo los del jugador que acaba de actuar).

- [ ] **Step 3: Compilar y ejecutar la suite**

```bash
cd "/c/Users/Aleja/Documents/Default Project/crawl/crawl-ref/source"
make -j"$(nproc)" TILES=y catch2-tests
```

Expected: compila sin errores y `All tests passed` (9386 assertions en 80 casos).

- [ ] **Step 4: Commit**

```bash
git add -- crawl-ref/source/player-reacts.h crawl-ref/source/player-reacts.cc crawl-ref/source/main.cc
git commit -m "Parameterize player_reacts and tick every scheduled player"
```

---

### Task 2: El bucle principal activa al jugador que marca el planificador

**Files:**
- Modify: `crawl-ref/source/main.cc`.

**Interfaces:**
- Consumes: `crawl_state.turn_scheduler.next_actor()` (M2a), `active_player`, `players` (M1), `viewwindow()`, `update_screen()`.
- Produces: `static void _activate_scheduled_player();` en `main.cc`.

- [ ] **Step 1: Añadir el helper y usarlo en el bucle principal**

Junto a las declaraciones estáticas de `main.cc` (zona de `static void _input();`, línea ~197) declarar:

```cpp
static void _activate_scheduled_player();
```

Definirlo antes del bucle principal (por ejemplo junto a `_input` o antes de la función que contiene el `while (true) _input();`):

```cpp
static void _activate_scheduled_player()
{
    const scheduled_actor actor = crawl_state.turn_scheduler.next_actor();
    if (actor.kind != scheduled_actor::PLAYER || actor.id == active_player)
        return;

    active_player = actor.id;
    viewwindow();
    update_screen();
}
```

En el bucle principal (línea ~493):

```cpp
    cursor_control ccon(!Options.use_fake_player_cursor);
    while (true)
        _input();
```

sustituir por:

```cpp
    cursor_control ccon(!Options.use_fake_player_cursor);
    while (true)
    {
        _activate_scheduled_player();
        _input();
    }
```

No cambiar las llamadas recursivas a `_input()` de otras funciones (`_run_input_with_keys`, repetición de comando): son del jugador activo en ese momento.

- [ ] **Step 2: Compilar el juego y pasar la suite**

```bash
make -j"$(nproc)" TILES=y
make -j"$(nproc)" TILES=y catch2-tests
```

Expected: `crawl.exe` actualizado y suite en verde.

- [ ] **Step 3: Commit**

```bash
git add -- crawl-ref/source/main.cc
git commit -m "Pick the next acting player from the scheduler in the main loop"
```

---

### Task 3: Verificación manual y cierre

**Files:** ninguno de código.

**Interfaces:**
- Consumes: `crawl.exe` y la suite de Task 2.
- Produces: evidencia de que el single-player no cambia; rama subida al fork.

- [ ] **Step 1: Partida manual de un jugador**

Ejecutar `./crawl.exe`: empezar una partida, moverse, luchar contra monstruos, descansar, bajar una escalera, guardar y salir, y retomar. Expected: todo igual que antes (turno del jugador, monstruos normales actuando una vez por turno, regeneración/veneno funcionando).

- [ ] **Step 2: Revisar el diff y subir**

```bash
git status -s -- ':!crawl-ref/source/contrib'
git log --oneline origin/coop-online..HEAD
git push origin coop-online
```

Expected: solo `player-reacts.h`, `player-reacts.cc`, `main.cc` y el documento del plan; rama `coop-online` actualizada en el fork.
