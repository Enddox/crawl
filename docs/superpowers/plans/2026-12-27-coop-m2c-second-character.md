# Coop M2c: segundo personaje en la partida (hotseat local) — Plan de implementación

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Poder arrancar una partida coop local de prueba con dos personajes en la misma mazmorra, cada uno con su ficha, controlados en hotseat por turnos según la iniciativa, con ambos presentes en el mundo.

**Architecture:** `setup_coop_partner()` crea al jugador 1 usando el mismo camino que los tests (`setup_game(ng2, false)` bajo `ScopedActivePlayer(1)` y `Options.no_save`), lo coloca en una casilla libre junto al jugador 0 y reinicia el planificador para 2 jugadores. `actor_at()` pasa a devolver cualquier jugador del planificador que ocupe la casilla. El bucle principal ya cambia de jugador activo y redibuja (M2b); se añade el aviso "Turno de X". El movimiento hacia la casilla del compañero se bloquea con un mensaje (el intercambio de casilla queda para más adelante). Se activa con la opción de línea de comandos `-coop-local`. Los monstruos todavía eligen como objetivo al jugador activo (se arregla en M2d); el guardado de partidas coop no está soportado aún (M2e).

**Tech Stack:** C++ (motor DCSS), Catch2, GNU Make, MSYS2/MinGW-w64 (`make TILES=y`).

**Spec:** `docs/superpowers/specs/2026-12-27-coop-dos-jugadores-design.md` (secciones 5.1, 5.3, 5.4 y 6, hito M2).

## Global Constraints

- El modo de un jugador debe comportarse igual que antes; sin `-coop-local` no cambia nada.
- Trabajo en `Enddox/crawl`, rama `coop-online`. Commits en inglés, uno por tarea. Nunca push a `upstream`.
- Build/tests en shell MSYS2 MinGW64 con `/mingw64/bin` en el PATH, desde `crawl-ref/source`: `make -j"$(nproc)" TILES=y` y `make -j"$(nproc)" TILES=y catch2-tests`. Existe `util/release_ver` con `0.36-a0` (ignorado por git).
- Los cambios en `contrib/` que deja el build no se stagean nunca. No dejar `crawl.exe` abierto durante el enlazado.

## Review Focus

- `actor_at()` con un solo jugador o con el planificador sin inicializar sigue devolviendo `&you` para la casilla de `you` (tests existentes y partida normal). Test en Task 1.
- `setup_coop_partner()` no debe crear archivos de guardado del jugador 1 ni tocar el guardado del jugador 0 (`Options.no_save` temporal). Revisión en Task 2 + prueba manual.
- Si no hay casilla libre junto al jugador 0, la partida sigue en modo de un jugador con un mensaje, sin dejar el planificador a medias. Revisión en Task 2.
- El jugador 1 no puede pisar la casilla del jugador 0 (mensaje y sin gastar turno); los monstruos pueden compartir casilla con el jugador inactivo en este prototipo (limitación conocida hasta M2d). Revisión en Task 2 + prueba manual.
- Con `-coop-local`, los turnos alternan según iniciativa (normalmente P0, P1, monstruos…; una acción lenta cede el turno) y la pantalla muestra la vista del jugador activo con el aviso de turno. Prueba manual en Task 3.

---

### Task 1: Presencia de los dos jugadores en el mundo (`actor_at` y `coop.h/.cc`)

**Files:**
- Create: `crawl-ref/source/coop.h`
- Create: `crawl-ref/source/coop.cc`
- Modify: `crawl-ref/source/Makefile.obj` (añadir `coop.o \` a `OBJECTS` en orden alfabético, entre `command.o \` y `coord.o \`; añadir `catch2-tests/test_coop.o \` ya existe).
- Modify: `crawl-ref/source/terrain.cc` (`actor_at`).
- Modify: `crawl-ref/source/catch2-tests/test_coop.cc` (tests de `actor_at` y de `coop_find_start_tile` básico).

**Interfaces:**
- Consumes: `players`, `MAX_PLAYERS`, `active_player` (M1); `crawl_state.turn_scheduler` (M2a); `setup_game(const newgame_def&, bool)` (`ng-setup.h`); `ScopedActivePlayer`.
- Produces (en `coop.h`):
  - `bool coop_tile_is_free(const coord_def &p);`
  - `coord_def coop_find_start_tile(const coord_def &origin);` (devuelve `coord_def(-1, -1)` si no encuentra).
  - `void setup_coop_partner(const newgame_def &ng);`
  - `#include "coord-def.h"` y `#include "newgame-def.h"` en `coop.h`.

- [ ] **Step 1: Escribir los tests que fallan**

Añadir a `crawl-ref/source/catch2-tests/test_coop.cc` (incluir `"coop.h"` y `"terrain.h"`):

```cpp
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
    // No env grid is loaded in this test: out-of-bounds coordinates only.
    REQUIRE(!in_bounds(coop_find_start_tile(coord_def(-100, -100))));
}
```

- [ ] **Step 2: Ejecutar y verificar que falla**

```bash
cd "/c/Users/Aleja/Documents/Default Project/crawl/crawl-ref/source"
make -j"$(nproc)" TILES=y catch2-tests-executable
```

Expected: falla porque `coop.h` / `coop_find_start_tile` no existen y `actor_at` no conoce al jugador 1.

- [ ] **Step 3: Implementar `coop.h` y `coop.cc`**

`coop.cc` incluye `AppHdr.h`, `coop.h`, `player.h`, `terrain.h`, `ng-setup.h`, `state.h`, `options.h`, `coordit.h`, `dungeon.h`, `env.h`, `mon-util.h`, `unwind.h`, `message.h` y `ng-setup.h`.

- `bool coop_tile_is_free(const coord_def &p)`:
  ```cpp
  bool coop_tile_is_free(const coord_def &p)
  {
      if (!in_bounds(p))
          return false;
      if (actor_at(p) || monster_at(p))
          return false;
      return feat_has_solid_floor(env.grid(p));
  }
  ```
- `coord_def coop_find_start_tile(const coord_def &origin)`:
  ```cpp
  coord_def coop_find_start_tile(const coord_def &origin)
  {
      if (!in_bounds(origin))
          return coord_def(-1, -1);
      for (int radius = 1; radius <= 8; ++radius)
      {
          for (radius_iterator ri(origin, radius, C_SQUARE); ri; ++ri)
          {
              if (ri->distance_from(origin) != radius) // or grid distance check
                  continue;
              if (coop_tile_is_free(*ri))
                  return *ri;
          }
      }
      return coord_def(-1, -1);
  }
  ```
  (Usar `grid_distance(origin, *ri) == radius` para recorrer solo el anillo; el orden del iterador es determinista.)
- `void setup_coop_partner(const newgame_def &ng)`:
  - `const coord_def spot = coop_find_start_tile(players[0].pos());`
  - si `!in_bounds(spot)`: `mpr("No room for a co-op partner; continuing alone."); return;`
  - `newgame_def ng2 = ng; ng2.name = "Ally";` (si coincide con `ng.name`, usar `"Companion"`).
  - Bloque:
    ```cpp
    {
        ScopedActivePlayer ctx(1);
        unwind_bool no_save(Options.no_save, true);
        players[1] = player();
        setup_game(ng2, false);
        you.set_position(spot);
    }
    crawl_state.turn_scheduler.reset(2);
    ```
  - Nota para el implementador: `setup_game(ng2, false)` no genera mazmorra y crea el `package` de guardado en memoria; con `Options.no_save` no abre archivo. Aceptado en el prototipo que reinicie el flujo del RNG.

- [ ] **Step 4: Cambiar `actor_at` en `terrain.cc`**

```cpp
actor* actor_at(const coord_def& c)
{
    if (!in_bounds(c))
        return nullptr;
    const int count = std::min(MAX_PLAYERS, std::max(1, crawl_state.turn_scheduler.player_count()));
    for (int slot = 0; slot < count; ++slot)
        if (players[slot].pos() == c)
            return &players[slot];
    return monster_at(c);
}
```
(Añadir los includes que falten, p. ej. `state.h`.)

- [ ] **Step 5: Tests y commit**

```bash
make -j"$(nproc)" TILES=y catch2-tests
git add -- crawl-ref/source/coop.h crawl-ref/source/coop.cc crawl-ref/source/terrain.cc \
  crawl-ref/source/Makefile.obj crawl-ref/source/catch2-tests/test_coop.cc
git commit -m "Add co-op partner helpers and multi-player actor_at"
```

Expected: suite en verde con los 2 casos nuevos.

---

### Task 2: Opción `-coop-local`, arranque del compañero y bloqueo de casilla

**Files:**
- Modify: `crawl-ref/source/options.h` (campo `coop_local`).
- Modify: `crawl-ref/source/initfile.cc` (enum `CLO_COOP_LOCAL`, `cmd_ops`, inicialización y handler).
- Modify: `crawl-ref/source/startup.cc` (llamar a `setup_coop_partner(ng)` tras `setup_game(ng)` en partida nueva).
- Modify: `crawl-ref/source/movement.cc` (bloquear pisar al compañero en `_handle_player_step`).
- Modify: `crawl-ref/source/main.cc` (aviso de turno en `_activate_scheduled_player`).

**Interfaces:**
- Consumes: `setup_coop_partner(const newgame_def&)` de Task 1; `actor_at` de Task 1.
- Produces: opción de línea de comandos `-coop-local` (`Options.coop_local`).

- [ ] **Step 1: Añadir la opción**

- `options.h` (junto a `bool no_save;`, línea ~630): `bool coop_local; // local hotseat two-player co-op prototype (dev)`.
- `initfile.cc`:
  - constructor de `game_options` (junto a `no_save(false),`, línea ~2669): `coop_local(false),`.
  - enum `commandline_option_type`: añadir `CLO_COOP_LOCAL,` justo antes de `CLO_NOPS`.
  - `cmd_ops[]`: añadir `"coop-local",` justo antes de `"reset-cache",`.
  - handler, después de `case CLO_NO_SAVE: ... break;` (línea ~6214):
    ```cpp
        case CLO_COOP_LOCAL:
            if (!rc_only)
                Options.coop_local = true;
            break;
    ```

- [ ] **Step 2: Arrancar el compañero en partida nueva**

En `startup.cc`, en la rama de partida nueva (línea ~1116):

```cpp
        clear_message_store();
        setup_game(ng);
        if (Options.coop_local)
            setup_coop_partner(ng);
        newchar = true;
```

Añadir `#include "coop.h"` y `#include "options.h"` si faltan.

- [ ] **Step 3: Bloquear pisar al compañero y avisar el turno**

En `movement.cc`, en `_handle_player_step` (línea ~928), después de la comprobación de `cannot_move()` y antes del bloque `if (mon)`:

```cpp
    // Co-op: the other player currently blocks the way.
    if (actor *other = actor_at(targ))
    {
        if (other->is_player() && other != &you)
        {
            mprf("You bump into %s.", other->as_player()->your_name.c_str());
            return false;
        }
    }
```

En `main.cc`, en `_activate_scheduled_player()`, tras `active_player = actor.id;` y antes de `viewwindow();`:

```cpp
    mprf("%s's turn.", you.your_name.c_str());
```

- [ ] **Step 4: Compilar el juego y pasar la suite**

```bash
make -j"$(nproc)" TILES=y
make -j"$(nproc)" TILES=y catch2-tests
```

Expected: `crawl.exe` actualizado y suite en verde.

- [ ] **Step 5: Commit**

```bash
git add -- crawl-ref/source/options.h crawl-ref/source/initfile.cc crawl-ref/source/startup.cc \
  crawl-ref/source/movement.cc crawl-ref/source/main.cc
git commit -m "Add -coop-local two-player hotseat prototype"
```

---

### Task 3: Prueba manual cooperativa y cierre

**Files:** ninguno de código.

**Interfaces:**
- Consumes: `crawl.exe` de Task 2.
- Produces: evidencia de la partida coop local; rama subida al fork.

- [ ] **Step 1: Partida coop local de prueba**

En la shell MSYS2: `./crawl.exe -coop-local`. Crear un personaje como siempre. Expected:
- Al empezar aparecen dos personajes adyacentes en la pantalla (el segundo con nombre `Ally`) y el registro muestra "`<nombre>`'s turn." / "`Ally`'s turn.".
- El turno alterna entre los dos según iniciativa: con acciones normales juega uno y luego el otro; si uno hace una acción lenta (p. ej. arma lenta/armadura pesada) el otro puede jugar antes; los monstruos actúan entre medias.
- Cada jugador se mueve, recoge objetos y ve su propio inventario (`i`) y su vista al llegarle el turno.
- Intentar moverse a la casilla del compañero muestra "You bump into Ally." y no gasta turno.

- [ ] **Step 2: Comprobar que sin la opción no cambia nada**

`./crawl.exe` sin `-coop-local`: partida normal de un jugador como en las pruebas anteriores.

- [ ] **Step 3: Revisar el diff y subir**

```bash
git status -s -- ':!crawl-ref/source/contrib'
git log --oneline origin/coop-online..HEAD
git push origin coop-online
```

Expected: solo los archivos de Tasks 1–2 y este plan; `coop-online` actualizada en el fork.
