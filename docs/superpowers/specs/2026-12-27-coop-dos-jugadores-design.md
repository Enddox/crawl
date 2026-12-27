# Diseño: coop online para dos jugadores en DCSS (escritorio Windows)

Fecha: 2026-12-27 (revisado: transporte de escritorio en lugar de WebTiles)
Estado: propuesta actualizada, pendiente de aprobación

## 1. Intención

Tener un fork local de Dungeon Crawl Stone Soup en el que dos personas, cada
una en su PC con su propio `crawl.exe` de escritorio (tiles/SDL, Windows),
jueguen una partida coop online con dos personajes propios en la misma
mazmorra: mismo mundo, mismos monstruos, mapa compartido, cada uno con su
ventana del juego. Los turnos de los dos jugadores y de los monstruos se
ordenan según la iniciativa real del juego (energía/velocidad), no en un orden
fijo. Uno de los dos hospeda la partida y el otro se une por red.

Se busca jugar con un amigo o pareja por internet, sin navegador ni servidor
dedicado. No es para contribuir a `crawl/crawl`: ese repo rechaza
contribuciones generadas por IA, así que todo el trabajo vive solo en el fork
local. La licencia del fork sigue siendo GPLv2+.

## 2. Objetivos y límites

### Objetivos de la v1

- Dos jugadores en la misma partida, cada uno con su personaje: especie,
  trasfondo, HP/MP, atributos, habilidades, inventario, equipo, hechizos, dios,
  mutaciones, XP y oro propios.
- Mundo compartido: mismo nivel, mismos monstruos, objetos del suelo, nubes,
  trampas y conocimiento del mapa.
- Juego de escritorio: el `.exe` de tiles/SDL es el juego y el cliente. Cada
  jugador abre una ventana del juego en su PC y juega con teclado y ratón.
  Nada de navegador ni de WebTiles.
- Host e invitado: el host crea la partida coop desde el menú del juego y
  muestra su IP, puerto y un código de sala; el invitado entra con "Unirse a
  partida coop" y escribe IP, puerto y código. Conexión TCP directa entre los
  dos `.exe`.
- Pantalla remota en modo espejo: el host ejecuta la simulación y dibuja la
  pantalla del jugador activo en su ventana; además manda cada fotograma al
  invitado, cuya ventana muestra la misma pantalla y le avisa cuándo es su
  turno. Solo el jugador activo puede mandar entrada.
- Orden de turnos por iniciativa: jugadores y monstruos compiten por energía en
  la misma línea temporal del juego (ver 5.2). Solo se pide entrada al jugador
  al que le toca.
- Creación de personajes: el host crea el suyo en su ventana y luego el
  invitado crea el suyo en la suya (la pantalla de creación viaja por el espejo
  y sus teclas vuelven al host); ambos ven "listo, esperando al otro" y al
  estar los dos empieza la partida.
- Guardar, cargar y reconectar: la partida se guarda en el host y se retoma
  esperando a que el invitado se una de nuevo. Si el invitado se cae, la
  partida se detiene cuando le toca su turno y puede reconectar mientras el
  host siga esperando.
- El modo de un jugador sigue funcionando exactamente igual que antes.

### No objetivos de la v1

- Navegador, WebTiles, servidor Linux o servidor dedicado.
- Más de dos jugadores (la arquitectura será para N, pero la UI y la red son
  para dos).
- Turnos simultáneos o en tiempo real: solo actúa un personaje por vez.
- PvP, matchmaking público, perforación de NAT automática, servidor de relevo,
  voz, cuentas, anti-trampas, cifrado fuerte (la v1 usa TCP en claro con código
  de sala; ver 5.5).
- Cross-play con Linux/macOS en la v1: se compila y prueba en Windows, aunque
  el diseño no dependa de APIs exclusivas más allá del shim de sockets.
- Balance específico para dos jugadores (los monstruos no escalan), bolsa
  común de XP u oro, revivir al caído, botín compartido.
- Que el invitado vea siempre su propia vista mientras espera: en la v1 ambas
  ventanas muestran la pantalla del jugador activo (ver 5.5).

### Anti-objetivos

- Reescribir el motor entero o introducir hilos/async en el proceso del juego.
- Romper o cambiar el comportamiento del modo de un jugador.
- Cambiar el formato de guardado del modo de un jugador.

## 3. Punto de partida (lo que hay hoy)

- Motor C++ monohilo y síncrono. `you` es un global (`player.h:147`) usado
  20.131 veces en 320 archivos (18.783 en 310 `.cc`); `you.pos()` aparece 1.465
  veces en 126 archivos. Está definido como `player you;` en `main.cc:174` y en
  `fake-main.hpp` (tests y monster). En `player.h:720-726`, `is_player()` tiene
  el assert `this == (actor*)&you` ("there can be only one"). Ya existe una
  macro `you` para el modo de depuración `DEBUG_GLOBALS`.
- Bucle principal en `main.cc`: `_input()` (línea 1085) espera un comando,
  `process_command()` lo ejecuta y, si `you.turn_is_over`, llama a
  `world_reacts()` (línea 2584). La UI lee teclas de forma bloqueante, también
  dentro de menús, apuntado e inventario anidados.
- `world_reacts()` hace reaccionar al mundo y llama a `handle_monsters(true)`
  (`mon-act.cc:2846`). Los monstruos tienen energía (`speed_increment`): actúan
  mientras `speed_increment >= 80` (`monster.cc:5436`), en una cola ordenada por
  energía. Cada acción del jugador (que dura `you.time_taken` auts; andar = 10)
  da a cada monstruo `speed * you.time_taken / 10` de energía
  (`_monster_add_energy`, `mon-act.cc:1748`) y los monstruos gastan energía por
  acción. Así, un monstruo de velocidad normal actúa una vez por turno de
  jugador y uno rápido varias.
- `player_reacts()` (`player-reacts.cc:1423`) se ejecuta una vez por acción y
  solo sobre `you`. Los sistemas compartidos del mundo leen `you.elapsed_time`
  del jugador activo (spawns y efectos temporizados en `timed-effects.cc`,
  marea de Shoals, lurkers, `last_seen_time` del mapa, respawn de compañeros de
  dios, `env.turns_on_level`).
- Los monstruos usan `you` como objetivo y observador (`mon-*.cc`: 1.114 usos).
- No hay nada de coop ni multijugador en el código.
- Escritorio tiles/SDL (`USE_TILE_LOCAL`): todo el juego y la UI corren en el
  proceso; la ventana SDL está en `windowmanager-sdl.cc` (eventos con
  `SDL_WaitEventTimeout` en la línea 946, presentación con `SDL_GL_SwapWindow`
  en la 1064), el render es OpenGL a través de `glwrapper`, y la UI (regiones,
  menús, inventario, HUD) vive en `tilesdl.cc`, `tileview.cc`, `uiresource` y
  `tilereg-*.cc`. El build no tiene nada de red.
- WebTiles (`USE_TILE_WEB`, `tileweb.cc` + servidor Python/Tornado + cliente
  JS) es otro build distinto, solo para navegador y Linux/WSL. No se usa en
  este diseño.
- Build de escritorio en Windows: `make TILES=y` en MSYS2 (MinGW-w64), vía
  recomendada por `crawl-ref/INSTALL.md`; el proyecto MSVC
  (`crawl-ref/source/MSVC/crawl-ref.sln`) existe pero está declarado no
  soportado. Tests Catch2 en `crawl-ref/source/catch2-tests` (objetivo
  `catch2-tests-executable`, ejecutable `catch2-tests`).
- Esta PC: Windows con VS2022 Community (MSVC 14.44) y Python 3.12 + PyYAML.
  No hay MSYS2, WSL, Docker ni Perl instalados.

## 4. Enfoques considerados

### 4.1 Motor con dos jugadores

1. **Contexto intercambiable + turnos por iniciativa (elegido).** Dos fichas
   `player` en el proceso; `you` pasa a significar "el jugador activo en este
   momento". Casi todo el código existente sigue compilando y funcionando sin
   reescribirse. El esfuerzo se concentra en lo que asume un solo jugador:
   objetivos de monstruos, áreas que afectan a ambos, visión por jugador,
   estado de control fuera de `player` y el planificador. Los turnos se ordenan
   con la misma energía/velocidad que ya usan los monstruos. Es el único camino
   que permite tener algo jugable sin reescribir el motor antes.
2. **Refactor explícito.** Pasar el jugador como parámetro a las funciones que
   usan `you`. Más limpio a largo plazo, pero son meses tocando casi todos los
   archivos antes de tener nada jugable. Descartado para empezar.
3. **Turnos simultáneos por reloj.** Los dos pueden actuar a la vez y los
   monstruos van por tiempo real. Obliga a convertir cada menú y espera
   bloqueante en una máquina de estados y a multiplexar entrada desde el primer
   día. Descartado para la v1.

### 4.2 Transporte entre los dos `.exe`

1. **Host autoritativo que renderiza + invitado en espejo (elegido).** El host
   ejecuta el motor completo y su ventana SDL normal. En cada fotograma
   presentado captura el framebuffer, lo comprime y lo manda al invitado; el
   `.exe` del invitado en modo "unirse" es una ventana SDL que muestra esos
   fotogramas y reenvía teclado y ratón. Reutiliza toda la UI de escritorio
   existente (menús, inventario, apuntado, creación de personaje) casi sin
   tocarla y el cliente nuevo es pequeño. Costes: más tráfico (fotogramas, poco
   para un juego por turnos) y que la simulación vive solo en el host.
2. **Motor como servidor de UI + cliente nativo del protocolo.** Reutilizar la
   serialización de interfaz que ya usa WebTiles (`tileweb.cc`: mapa, menús,
   HUD, layouts) por TCP y escribir en C++/SDL un cliente nativo que la dibuje
   (equivalente a portar el cliente JS, ~1.800 líneas más plantillas y CSS).
   Más limpio y con menos tráfico, pero mucho más trabajo y más sitios donde
   fallar. Descartado para la v1; el protocolo queda como referencia si algún
   día se quiere separar del todo la UI del motor.

## 5. Diseño

### 5.1 Estado de los jugadores y contexto activo

- `players[2]` (tipo `player`) contiene las dos fichas. `you` deja de ser un
  objeto global y pasa a resolver al jugador activo:
  `constexpr int MAX_PLAYERS = 2; extern player players[MAX_PLAYERS]; extern int
  active_player; #define you (players[active_player])`. Lo que ya vive dentro
  de `player` (HP, atributos, `inv`, `spells`, `duration`, `props`, dios,
  mutaciones, etc.) es por jugador automáticamente. La rama `DEBUG_GLOBALS`
  conserva su propia definición de `you`.
- `player::is_player()` deja de asumir que solo existe `you`: el assert
  comprueba que `this` es alguno de los slots.
- `ScopedActivePlayer(slot)` (RAII) cambia `active_player` y lo restaura al
  salir. Se usa en los tramos que deben ejecutarse "como" un jugador concreto:
  un monstruo atacando al jugador 1 mientras el contexto era el 2, el render
  de cada jugador, la creación de personaje, la muerte.
- El mundo (`env`, monstruos, objetos del suelo, nubes, trampas) queda
  compartido sin cambios. El conocimiento del mapa (`env.map_knowledge`) es
  compartido para los dos.
- Estado de control que hoy es de un solo jugador y vive fuera de `player` o en
  `crawl_state` (viaje automático y su ruta, descanso/repetir, autoexplorar,
  macros y buffer de teclas, `prev_cmd`, `repeat_cmd`, delays
  `current_delay()`, cursor de apuntado) se agrupa en una estructura por
  jugador (`PlayerControl`) accesible desde el contexto activo. `env` y
  `crawl_state` dejan de guardar viaje, ruta, descanso, repetir y delays: pasan
  a `PlayerControl`. Cuando al jugador `i` le toca turno:
  - si tiene un delay en curso (`you_are_delayed()`), se ejecuta su paso de
    delay automáticamente como acción de ese turno (ponerse armadura,
    memorizar, canalizar, etc.), sin pedir teclas;
  - si está viajando, descansando o repitiendo, se ejecuta su siguiente paso
    automático como acción de ese turno;
  - si no, se le pide el comando.
  Así los delays, el viaje y el descanso se intercalan con el otro jugador y
  con los monstruos sin cancelarse ni bloquear al compañero.
- Ajustes, keymap y rc/Lua (`Options`, `initfile.cc`) son estado global del
  proceso: en la v1 ambos jugadores usan la configuración del host. Queda
  documentado como limitación conocida; tener configuración por jugador es
  trabajo posterior.
- Cualquier caché estático que dependa de `you` se audita y se invalida o
  mueve al cambiar de jugador activo (campo de visión, conocimiento de
  monstruos, etc.).

### 5.2 Reloj y orden de turnos (iniciativa)

Se añade un reloj global `world_time` (auts, la unidad de `you.time_taken`;
andar = 10) y el estado del planificador en una estructura `TurnScheduler`
dentro de `crawl_state`.

- **Jugadores.** Cada uno tiene `ready_at` (instante en que podrá volver a
  actuar). Al empezar la partida ambos están listos en `world_time = 0`. Cuando
  el jugador `i` actúa en el instante `t` durante `d = you.time_taken` auts, el
  reloj avanza a `t + d` para todos y su `ready_at` pasa a ser `t + d`. Queda
  listo inmediatamente, pero los demás que llevaban esperando desde antes tienen
  prioridad (ver más abajo). Una acción barata (haste, arma rápida) lo deja
  listo antes que una cara (armadura pesada, arma lenta), así que actúa más
  veces por unidad de tiempo; el mismo efecto que la velocidad de los
  monstruos.
- **Monstruos.** Conservan su energía (`speed_increment`, umbral 80, ganancia
  `speed * d / 10`, coste por acción). Al avanzar el reloj `d` auts se aplica la
  ganancia a todos los monstruos vivos de una vez, junto con el resto del
  "tic" que hoy ocurre una vez por acción del jugador (cuenta atrás de
  encantamientos, nubes sobre monstruos inmóviles, etc.). Para ordenar a los
  monstruos frente a los jugadores se calcula en qué instante dentro del
  intervalo `[t, t + d]` cruzaron el umbral:
  `ready_at = t + (80 - energia_anterior) * 10 / speed`. Los que ya estaban
  listos para cuando termina la acción se ordenan por energía sobrante
  (`speed_increment` descendente), como hace hoy la cola.
- **Elección del siguiente actor.** Al terminar una acción en el instante `T`,
  está listo todo actor con `ready_at <= T`. Se elige, en este orden:
  1. el que lleva más tiempo listo (`ready_at` más antiguo);
  2. a igualdad de `ready_at`, primero los monstruos (por energía sobrante,
     como hoy), luego los jugadores por orden de asiento.
  Un monstruo ejecuta una acción y gasta energía; si le queda energía
  suficiente vuelve a entrar en la cola para ser elegido otra vez. Un jugador
  recibe el prompt (o ejecuta su paso automático de delay/viaje/descanso, ver
  5.1) y su acción vuelve a avanzar el reloj.
- **Tick de los dos jugadores.** En cada avance del reloj por `d` auts se
  ejecuta también la parte de `player_reacts()` (`player-reacts.cc:1423`) de
  cada jugador vivo, cada uno bajo su `ScopedActivePlayer` y usando `d` en vez
  de `you.time_taken`: duración de estados, veneno, regeneración, nubes y
  terreno bajo sus pies, hambre, constricción, ticks de dios, teleportitis y
  reacciones de sigilo. Ningún personaje se congela mientras juega el otro.
- **Reloj compartido y contadores por jugador.** `world_time` es la única
  fuente de tiempo para los sistemas del mundo: efectos temporizados y spawns
  de `handle_time()` (`timed-effects.cc`), marea de Shoals, timers de monstruos
  y lurkers, `last_seen_time` del mapa, respawn de compañeros de dios y
  `env.turns_on_level`. Los sistemas compartidos que hoy leen
  `you.elapsed_time` pasan a leer el reloj compartido. Cada jugador conserva
  sus contadores personales (su tiempo jugado, `num_turns`, estadísticas y
  puntuación) para su ficha y el resumen final. Con un solo jugador ambos
  relojes coinciden y el comportamiento no cambia.
- **Equivalencia con un jugador.** Con un solo jugador, tras cada acción su
  `ready_at` es igual a `T`, el reloj avanza `d`, los monstruos ganan energía
  igual que hoy y actúan todos los que estén listos antes de volver a pedir
  entrada. El comportamiento es el del juego actual.
- **Ejemplo.** Dos jugadores normales (andar = 10) al lado de un monstruo de
  velocidad normal con energía 70. En `t = 0` ambos jugadores están listos;
  desempata el asiento: actúa J1 y el reloj pasa a 10; el monstruo sube a 80 y
  queda listo en 10; J2 llevaba listo desde 0, así que actúa en `[10, 20]`; el
  monstruo sube a 90 y, al terminar la acción, J1 y el monstruo llevan listos
  desde 10: desempata el monstruo, que actúa dos veces (baja a 80 y luego a 70)
  porque la acción de J2 le dio energía para dos acciones. Después actúa J1.
  Un jugador con armadura pesada (andar = 15) cede turnos con más frecuencia;
  uno apurado deja al monstruo menos energía por acción.
- **Refactor de `handle_monsters()`.** Se separa en (a) `monster_tick(d)`: la
  ganancia de energía y el resto de procesos que hoy corren una vez por acción
  de jugador sobre todos los monstruos, usando `d` y no `you.time_taken`; y
  (b) "que actúe este monstruo listo": la parte de `_pre_monster_move`,
  `handle_monster_move` y `_post_monster_move` que corresponde a una acción
  concreta. El planificador sustituye al bucle `while (!monster_queue.empty())`
  por "elegir siguiente actor".
- **`you.time_taken` en código de monstruos.** Durante los turnos de monstruos
  ya no hay un "jugador activo" natural. Los usos de `you.time_taken` dentro de
  `mon-*.cc` y rutas relacionadas pasan a leer el último intervalo de reloj
  (`d`) desde el estado compartido. Se auditan también los usos de `you` como
  observador en esas rutas (ver 5.3).
- **UI del orden.** La ventana muestra "Tu turno" o "Esperando a <nombre>" en
  la parte del invitado, y puede enseñar la cola de próximos turnos; no es
  imprescindible para la v1.

### 5.3 Monstruos y combate con dos jugadores

- **A quién atacan.** `mon->target` sigue siendo una coordenada, pero los
  monstruos ya no pueden asumir que el jugador es `you`: se añade la lista de
  jugadores vivos y una función de objetivo (el jugador vivo más cercano que el
  monstruo pueda ver, con cierta persistencia para no cambiar de objetivo cada
  turno). Se revisan los sitios de `mon-*.cc` que comparan contra `you.pos()` o
  usan `you` como "el jugador" y se sustituyen por objetivo/jugador concreto o
  por el jugador activo cuando corresponda (mensajes, sonidos).
- **Ataques y efectos contra un jugador concreto.** Las rutas que aplican daño
  o efectos a un jugador se ejecutan dentro de `ScopedActivePlayer(objetivo)`,
  de modo que resistencias, escudos, estados, muerte y mensajes usan la ficha
  correcta. Se auditan las funciones que asumen "el jugador" sin recibir a
  quién (por ejemplo, las que llaman a `ouch`/`lose_hp`/`player_die` o aplican
  efectos de hechizo) y se convierten en "aplicar a este jugador" o "aplicar a
  cada jugador alcanzado".
- **Áreas y rayos.** Un rayo, explosión, nube o aura puede alcanzar a los dos
  jugadores; cada afectado se procesa con su contexto. Los efectos de terreno
  (agua, liquidez) no cambian.
- **XP y atribución de bajas.** La XP de cada monstruo muerto se reparte entre
  los jugadores según el daño que haya hecho cada uno; el daño de aliados e
  invocaciones se acredita a su dueño. `monster` guarda el daño acumulado por
  jugador (se serializa en `tags.cc`) y se apoya en `blame_damage` y en el
  reparto que ya usa `_calc_player_experience()` (`mon-death.cc:245-316`).
  Las muertes por veneno, trampa o terreno se acreditan con la misma
  atribución. La XP se aplica al jugador que la gana en el acto, aunque no
  tenga el turno, bajo su contexto.
- **Contacto entre jugadores.** No hay PvP: un jugador no puede apuntar al
  otro con cuerpo a cuerpo, armas a distancia ni hechizos dirigidos. El otro
  jugador se trata como aliado a efectos de movimiento: se puede intercambiar
  casilla con él al moverse hacia su casilla, pero no atravesarlo. Áreas,
  rayos, nubes y auras sí afectan a los dos. Los objetos del suelo son del que
  los coge.
- **Visión, mensajes y ruido.** La vista y el campo de visión se calculan
  siempre para el jugador activo en el momento de dibujar o de decidir qué ve
  ese jugador. En la v1 el registro de mensajes es compartido: ambos jugadores
  ven los mismos mensajes del mundo (no hay información secreta entre
  compañeros). El ruido y los sonidos se generan una vez, sin duplicarse por
  jugador.
- **Aliados y criaturas invocadas.** Hoy se reconocen por ser "del jugador"
  (`summoner == MID_PLAYER`, checks con `you`). Se les asigna un dueño (slot 0 o
  1); los checks de lealtad/control responden al dueño y al jugador activo
  según el caso. Los aliados de J1 no obedecen a J2. Las habilidades de dios o
  hechizos que sean demasiado dependientes de un solo jugador se inventarían y
  se adaptan o se limitan en la v1, documentándolo.
- **Efectos que mueven o expulsan.** Los efectos que mueven o expulsan al
  jugador (destierro, Abismo, teletransporte, huida) se revisan uno a uno en
  la fase de reglas coop (5.4); los que no se puedan adaptar se bloquean en
  coop con un mensaje claro.

### 5.4 Reglas de la partida coop

- **Nivel y escaleras.** Los dos jugadores están siempre en el mismo nivel.
  Cuando uno usa una escalera (subir o bajar), el otro se mueve con él y
  aparece en la escalera correspondiente del nuevo nivel, o en una casilla
  libre adyacente si está ocupada. Se revisan las transiciones que hoy asumen
  un solo jugador (descenso/ascenso, huida, portales, Abismo, Laberinto,
  Ziggurat, Cocytus y similares) y se decide para cada una: arrastrar al
  compañero, bloquearla en coop o adaptarla. Las que separarían a los jugadores
  en niveles distintos quedan bloqueadas o adaptadas en la v1.
- **Muerte.** Si cualquiera de los dos muere, la partida coop termina para
  ambos y se muestra un resumen con los dos personajes. No hay revivir ni
  fantasma en la v1. El superviviente no sigue en solitario.
- **Inicio.** Los dos aparecen en la entrada del nivel inicial, en casillas
  libres adyacentes a la escalera de subida (o la más cercana libre). Empieza
  el turno el jugador con `ready_at` más antiguo; a igualdad, el asiento 0.
- **Progresión.** Cada jugador tiene su propia ficha de XP (repartida según el
  daño causado, ver 5.3) y su propio oro. Los monstruos no escalan por ser dos.
  Los objetos del suelo son compartidos: el que lo coge, lo tiene (con
  confirmación de "esto es para X" más adelante si hace falta).
- **Guardado.** La partida coop se guarda en el host, en su slot de guardado
  habitual, con el estado del mundo como hoy más las dos fichas de jugador (la
  ficha 0 con los tags actuales y la ficha 1 en un bloque adicional) y el daño
  por jugador de cada monstruo. Al cargar una partida coop, el host queda
  esperando en la pantalla de "esperando invitado" con su IP, puerto y código
  de sala; cuando el invitado se une, se restauran las dos fichas y el
  planificador y la partida sigue. El invitado no guarda nada en disco. Los
  récords/puntuación de la v1 quedan asociados al host con una marca de coop;
  el resumen final incluye a ambos.

### 5.5 Entrada, pantallas y transporte (escritorio, host + espejo)

- **Quién simula.** Solo el host ejecuta el motor y el planificador. El
  invitado no simula el mundo: su `.exe` en modo "unirse" es una ventana SDL
  que muestra lo que le llega y reenvía su entrada. Toda la información del
  juego viaja en un único sentido (host → invitado) salvo la entrada.
- **Qué se ve.** El host dibuja siempre la pantalla del jugador activo: su
  propia vista, HUD, inventario, menús, apuntado, mensajes y la pantalla de
  creación de personaje cuando le toca al jugador de ese turno. El invitado
  recibe exactamente esos mismos fotogramas, así que las dos ventanas muestran
  lo mismo en cada momento. Sobre la ventana del invitado se dibuja una banda
  local que no forma parte del juego: "TU TURNO" cuando el activo es el
  invitado (asiento 1) y "Esperando a <nombre del host>" cuando el activo es el
  host. Mientras espera, el invitado ve jugar al host en directo; cuando le
  toca, el host ve la pantalla del invitado.
- **Captura y envío de fotogramas.** Se engancha la captura Justo antes de
  `SDL_GL_SwapWindow` (`windowmanager-sdl.cc:1064`): `glReadPixels` del
  framebuffer por defecto, volteo vertical, codificación en PNG (libpng ya se
  usa en el build de tiles) o, si el PNG resulta lento, zlib sobre los píxeles;
  se envía por TCP solo cuando el fotograma cambia y se limita la frecuencia
  (máximo ~15 fps mientras haya cambios; un juego por turnos no necesita más).
  El paquete lleva ancho, alto y formato; el invitado redibuja el último
  fotograma recibido si su ventana se redimensiona o se expone.
- **Entrada del invitado.** El cliente del invitado captura eventos SDL de
  teclado y ratón y los reenvía; el host los convierte en los mismos eventos
  SDL (`SDL_PushEvent`) que habría generado su propia ventana cuando el jugador
  activo es el invitado, de modo que el manejo existente (keymap del host, menús,
  apuntado con ratón, clics) no cambia. Los eventos del invitado se descartan
  cuando no es su turno. La traducción de teclas se hace en el host con su
  configuración, así que el invitado no necesita rc propio. El ratón del
  invitado se escala si el tamaño de su ventana no coincide con el del
  fotograma; en la v1 la ventana del invitado se ajusta al tamaño recibido para
  evitarlo.
- **Protocolo TCP.** Conexión TCP directa entre los dos `.exe`, puerto por
  defecto 34567 configurable en el host. Mensajes con cabecera de tipo y
  longitud, sin cifrar, con un código de sala aleatorio (por ejemplo 6
  caracteres) que el host muestra y el invitado debe escribir al unirse.
  - Host → invitado: `WELCOME` (asiento asignado y tamaño de ventana),
    `FRAME` (fotograma codificado), `TURN` (a quién le toca y si es el
    invitado), `SCREEN` (pantalla de espera de reconexión/cierre), `PING`.
  - Invitado → host: `JOIN` (código de sala y nombre), `KEY` / `MOUSE`
    (eventos SDL serializados), `PONG`.
  Al ser TCP, el orden y la entrega están garantizados; el host no espera
  confirmación de cada fotograma, solo descarta fotogramas viejos si la cola de
  envío se acumula.
- **Menú y flujo de partida.**
  1. Host: en el menú de inicio elige "Coop: crear partida", indica el puerto
     (por defecto 34567). El juego muestra la IP local del host, el puerto y el
     código de sala, y queda escuchando.
  2. Invitado: arranca su `.exe`, elige "Coop: unirse", escribe IP, puerto y
     código. Si el código no coincide, el host rechaza la conexión.
  3. Empieza la creación de personaje: primero el host crea el suyo (su ventana
     local); después el invitado crea el suyo (la pantalla de creación del
     invitado se renderiza en el host y viaja por el espejo, y sus teclas
     vuelven). Cada uno ve "listo, esperando al otro" cuando termina.
  4. Con los dos personajes listos empieza la partida (ver 5.4).
- **Desconexión y reconexión.** Si se cae la conexión del invitado (cierre de
  ventana, corte de red), el host lo nota por TCP y, cuando le toca el turno al
  invitado, se queda esperando y muestra "Invitado desconectado, esperando
  reconexión". El invitado puede volver a arrancar su `.exe`, "Coop: unirse"
  con la misma IP, puerto y código (mientras la partida siga abierta) y retomar
  su asiento. El host puede cerrar la partida en cualquier momento desde el
  menú (se guarda como partida coop). Si se cae el host, la partida termina
  para el invitado, que vuelve a su menú con un aviso. Un invitado que se une a
  una partida coop guardada la retoma con el host.
- **Seguridad y exposición.** Es TCP en claro pensado para jugar con alguien de
  confianza: el código de sala evita que un tercero que escuche el puerto se
  cuele, pero no hay cifrado ni autenticación fuerte en la v1. La entrada del
  invitado se valida (tamaños, tipos, eventos permitidos) para que un cliente
  raro no rompa el host.

### 5.6 Build, ejecución y plataforma

- Se compila el `.exe` de escritorio con MSYS2 (MinGW-w64) en Windows:
  `make -j"$(nproc)" TILES=y` en `crawl-ref/source`. Sin WSL ni WebTiles.
- La capa de red usa Winsock2 en Windows (`ws2_32`, se añade a los enlaces del
  makefile en builds Windows) detrás de un shim pequeño con la misma interfaz
  para POSIX, para que el código de red no dependa de la plataforma.
- Para probar en una sola PC se ejecutan dos instancias de `crawl.exe`: una
  hospeda y la otra se une a `127.0.0.1`. Para jugar con otra persona por
  internet: reenvío del puerto TCP en el router del host, o una VPN de malla
  tipo Tailscale/ZeroTier; para LAN basta la IP local. Documentarlo es parte
  de M5.
- Tests: los Catch2 existentes deben seguir pasando; se añaden tests unitarios
  del planificador (orden de turnos, energía, equivalencia con un jugador), del
  protocolo TCP (serialización de mensajes, código de sala, rechazo de basura)
  y de la atribución de XP. Las pruebas con dos ventanas son manuales.

## 6. Hitos

Cada hito tiene un criterio de salida; el plan detallado de tareas se escribe
aparte, tras aprobar este diseño.

- **M0. Entorno y build base de escritorio.** MSYS2 con toolchain MinGW-w64 y
  dependencias; working copy en LF; `make TILES=y` produce `crawl.exe`; los
  tests Catch2 pasan; se juega una partida de un jugador en la ventana SDL.
- **M1. Motor con contexto activo.** `players[2]`, `you` como jugador activo,
  `ScopedActivePlayer`, `is_player()` corregido. Criterio: el modo de un
  jugador se comporta igual y los tests pasan.
- **M2. Prototipo local de dos personajes.** `PlayerControl` por jugador,
  planificador por iniciativa con monstruos, dos personajes en la misma
  partida, objetivo de monstruos y efectos a ambos, escaleras, muerte y
  guardado, todo en un solo cliente/teclado (hotseat local, sin red).
  Criterio: se puede jugar una partida coop entera en local sin bloqueos ni
  corrupción; es el punto de go/no-go.
- **M3. Red y espejo remoto.** Menú coop de crear/unirse, protocolo TCP con
  código de sala, captura y envío de fotogramas, entrada remota del invitado,
  banda de turno en la ventana del invitado. Criterio: dos `crawl.exe` en la
  misma PC (127.0.0.1) o en dos PCs de la LAN juegan una partida coop.
- **M4. Reglas coop completas.** Creación de los dos personajes, inicio,
  escaleras y transiciones revisadas, muerte y fin de partida, guardado/carga
  de la partida coop con espera de reconexión, reconexión del invitado caído.
- **M5. Pulido y documentación.** Indicadores de turno/orden más claros,
  ajustes de rendimiento de captura/codificación, límites de ancho de banda,
  documentación de conexión por internet (puerto/Tailscale), limitaciones
  conocidas y guía de pruebas.

## 7. Riesgos

- **Estado global oculto que rompa el contexto intercambiable.** Mitigación:
  M1 pronto, auditoría de estáticos y `you` fuera de `player`; el prototipo
  local M2 es el punto de control.
- **Monstruos y efectos con `you` (más de mil usos en `mon-*.cc`).**
  Mitigación: inventario por rutas, `ScopedActivePlayer`, y en la v1 simplificar
  o bloquear lo que no se pueda adaptar con seguridad.
- **Transiciones de nivel y ramas especiales.** Mitigación: inventario y
  decisión por transición; bloquear en coop lo dudoso.
- **Captura y codificación de fotogramas (OpenGL, tamaño de ventana, latencia,
  ancho de banda).** Mitigación: hook único antes de `SDL_GL_SwapWindow`, PNG o
  zlib según medición, límite de fps, envío solo con cambios; hito M3 aislado
  con prueba en loopback.
- **Entrada remota (traducción de teclas, ratón, escalado, foco).**
  Mitigación: inyectar eventos SDL en el host cuando el invitado es el activo y
  descartarlos fuera de su turno; probar teclado primero y ratón después.
- **Conectividad por internet (NAT, puertos).** Mitigación: documentar reenvío
  de puerto o Tailscale; no se promete conexión sin configuración en la v1.
- **Alcance.** Es un proyecto de meses. Mitigación: hitos con criterio de
  salida y M2 como go/no-go; si M2 no sale, replantear el producto.

## 8. Decisiones tomadas por el asistente (corregibles)

- Turnos alternos ordenados por la iniciativa real del juego (energía y
  velocidad), con jugadores y monstruos en la misma cola. Pedido por el
  usuario; el detalle de desempates es decisión del asistente.
- Dos jugadores; arquitectura preparada para N pero sin UI para más.
- Mapa recordado compartido y registro de mensajes compartido.
- Muerte de cualquiera termina la partida en la v1.
- Las escaleras mueven a los dos; las transiciones que separarían al equipo se
  bloquean o adaptan.
- Sin escalado de monstruos; oro individual y objetos del suelo para el que los
  coja.
- XP repartida entre los jugadores según el daño causado a cada monstruo; el
  daño de aliados e invocaciones se acredita a su dueño. Se aplica al instante,
  aunque el que la gana no tenga el turno.
- Sin PvP directo: no se puede apuntar al compañero; se intercambia casilla
  con él como con un aliado; áreas, rayos, nubes y auras afectan a ambos.
- En cada avance del reloj se tickean los dos jugadores (estados, veneno,
  regeneración, dioses, etc.), no solo el que acaba de actuar.
- El reloj compartido es la fuente de tiempo de los sistemas del mundo; cada
  jugador conserva sus contadores personales para su ficha y el resumen.
- Los delays y las actividades automáticas (viaje, descanso, repetir) se
  reanudan como acción automática cuando le toca el turno a ese jugador; no se
  cancelan ni bloquean al compañero.
- Keymap, opciones y rc/Lua compartidos: ambos usan la configuración del host
  en la v1.
- Transporte de escritorio con host autoritativo y espejo de fotogramas; las
  dos ventanas muestran la pantalla del jugador activo.
- Conexión TCP directa por IP y puerto, con código de sala; sin cifrado ni
  servidor de relevo en la v1.
- La partida coop se guarda en el host; al cargarla, el host espera a que el
  invitado se una. El invitado no guarda nada.
- Si un jugador se desconecta, la partida espera su turno sin límite; el host
  puede cerrar la partida (se guarda) y el invitado puede retomar al volver a
  unirse mientras siga abierta.
- Build de Windows con MSYS2/MinGW-w64 (`make TILES=y`). El modo de un jugador
  no cambia.

## 9. Preguntas abiertas

- ¿Cómo se conectará tu amigo por internet: misma red local, reenvío de puerto
  en tu router o Tailscale/ZeroTier? No cambia el diseño del software, sí lo
  que habrá que documentar y probar en M3/M5.

## 10. Lo que queda para el plan

- Inventario detallado de usos de `you` por área (objetivos de monstruos,
  efectos, aliados, transiciones) para convertirlos en tareas concretas.
- Diseño detallado de los mensajes del protocolo TCP y de la máquina de
  estados del menú coop (host/join/espejo).
- Orden de tareas dentro de cada hito, con sus pruebas.
