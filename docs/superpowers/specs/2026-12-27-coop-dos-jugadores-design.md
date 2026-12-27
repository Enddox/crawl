# Diseño: coop online para dos jugadores en DCSS

Fecha: 2026-12-27
Estado: propuesta (pendiente de aprobación)

## 1. Intención

Tener un fork local de Dungeon Crawl Stone Soup en el que dos personas, cada
una desde su navegador, jueguen una partida coop con dos personajes propios en
la misma mazmorra: mismo mundo, mismos monstruos, mapa compartido, cada uno con
su pantalla. Los turnos de los dos jugadores y de los monstruos se ordenan
según la iniciativa real del juego (energía/velocidad), no en un orden fijo.

Se busca jugar con un amigo o pareja por internet. No es para contribuir a
`crawl/crawl`: ese repo rechaza contribuciones generadas por IA, así que todo
el trabajo vive solo en el fork local. La licencia del fork sigue siendo GPLv2+.

## 2. Objetivos y límites

### Objetivos de la v1

- Dos jugadores en la misma partida, cada uno con su personaje: especie,
  trasfondo, HP/MP, atributos, habilidades, inventario, equipo, hechizos, dios,
  mutaciones, XP y oro propios.
- Mundo compartido: mismo nivel, mismos monstruos, objetos del suelo, nubes,
  trampas y conocimiento del mapa.
- Cada jugador ve su propia pantalla en su navegador: su vista, su HUD, sus
  menús y su inventario. El que no tiene el turno ve un aviso de espera.
- Orden de turnos por iniciativa: jugadores y monstruos compiten por energía en
  la misma línea temporal del juego. Solo se pide entrada al jugador al que le
  toca.
- Lobby con invitación: el primero crea la partida coop, el segundo se une con
  un enlace o código, cada uno crea su personaje y la partida empieza cuando
  ambos están listos.
- Guardar, cargar y reconectar: la partida coop se guarda y se retoma; si un
  cliente se desconecta, la partida espera su turno y permite retomar.
- El modo de un jugador sigue funcionando exactamente igual que antes.

### No objetivos de la v1

- Más de dos jugadores (la arquitectura será para N, pero la UI y el lobby son
  para dos).
- Turnos simultáneos o en tiempo real: solo actúa un personaje por vez.
- PvP, emparejamiento público, voz, cuentas nuevas.
- Balance específico para dos jugadores (los monstruos no escalan), XP
  compartida, revivir al caído, botín compartido.
- Coop fuera del navegador (WebTiles): nada de consola local ni tiles de
  escritorio para dos jugadores.
- Móvil u otras plataformas.

### Anti-objetivos

- Reescribir el motor entero o introducir hilos/async en el proceso del juego.
- Romper o cambiar el comportamiento del modo de un jugador.
- Cambiar el formato de guardado del modo de un jugador.

## 3. Punto de partida (lo que hay hoy)

- Motor C++ monohilo y síncrono. `you` es un global (`player.h:147`) usado
  20.131 veces en 320 archivos (18.783 en 310 `.cc`); `you.pos()` aparece 1.465
  veces en 126 archivos.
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
- Los monstruos usan `you` como objetivo y observador (`mon-*.cc`: 1.114 usos).
- WebTiles: un proceso C++ por partida habla por socket Unix con el servidor
  Python/Tornado (`crawl-ref/source/webserver/`). Un dueño manda entrada; los
  espectadores solo reciben mapa y mensajes (`process_handler.py:1064`,
  `ws_handler.py:1313`). El servidor solo corre en Linux/macOS/WSL (README de
  `webserver`; `fcntl`/`pty`/`termios`). No hay coop ni multijugador en el
  código.
- Build WebTiles: `make WEBTILES=y` en `crawl-ref/source`; servidor:
  `python3 webserver/server.py`; lobby en `http://localhost:8080`. Hay tests
  Catch2 en `crawl-ref/source/catch2-tests` (objetivo `catch2-tests-executable`).
- Esta PC: Windows con VS2022 (MSVC 14.44) y Python 3.12 + PyYAML. No hay WSL
  ni Docker instalados.

## 4. Enfoques considerados

1. **Contexto intercambiable + turnos por iniciativa (elegido).** Dos fichas
   `player` en el proceso; `you` pasa a significar "el jugador activo en este
   momento". Casi todo el código existente sigue compilando y funcionando sin
   reescribirse. El esfuerzo se concentra en lo que asume un solo jugador:
   objetivos de monstruos, áreas que afectan a ambos, visión por jugador,
   estado de control fuera de `player` y el transporte a dos clientes. Los
   turnos se ordenan con la misma energía/velocidad que ya usan los monstruos.
   Es el único camino que permite tener algo jugable sin reescribir el motor
   antes.
2. **Refactor explícito.** Pasar el jugador como parámetro a las funciones que
   usan `you`. Más limpio a largo plazo, pero son meses tocando casi todos los
   archivos antes de tener nada jugable. Descartado para empezar.
3. **Turnos simultáneos por reloj.** Los dos pueden actuar a la vez y los
   monstruos van por tiempo real. Obliga a convertir cada menú y espera
   bloqueante en una máquina de estados y a multiplexar entrada desde el primer
   día. Descartado para la v1; encaja más adelante si alguna vez se quiere.

## 5. Diseño

### 5.1 Estado de los jugadores y contexto activo

- `players[2]` (tipo `player`) contiene las dos fichas. `you` deja de ser un
  objeto global y pasa a resolver al jugador activo, por ejemplo con
  `extern player players[MAX_PLAYERS]; extern int active_player;` y una macro
  `#define you (players[active_player])` (o equivalente que no obligue a tocar
  los usos existentes de `you.campo`). Lo que ya vive dentro de `player` (HP,
  atributos, `inv`, `spells`, `duration`, `props`, dios, mutaciones, etc.) es
  por jugador automáticamente.
- `ScopedActivePlayer(slot)` (RAII) cambia `active_player` y lo restaura al
  salir. Se usa en los tramos que deben ejecutarse "como" un jugador concreto:
  un monstruo atacando al jugador 1 mientras el contexto era el 2, el render de
  cada cliente, la creación de personaje, la muerte.
- El mundo (`env`, monstruos, objetos del suelo, nubes, trampas) queda
  compartido sin cambios. El conocimiento del mapa (`env.map_knowledge`) es
  compartido para los dos.
- Estado de control que hoy es de un solo jugador y vive fuera de `player` o en
  `crawl_state` (viaje automático y su ruta en `env`, descanso/repetir,
  autoexplorar, macros y buffer de teclas, `prev_cmd`, `repeat_cmd`, delays
  `current_delay()`, cursor de apuntado) se agrupa en una estructura por
  jugador (`PlayerControl`) accesible desde el contexto activo. Para la v1 basta
  con: guardar macros/buffer por jugador, y cancelar viaje/descanso/repetir del
  jugador que deja de estar activo antes de cambiar el contexto. El resto del
  estado de control se puede ir moviendo a medida que se detecte.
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
  veces por unidad de tiempo; exactamente el mismo efecto que la velocidad de
  los monstruos.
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
  recibe el prompt y su acción vuelve a avanzar el reloj.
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
- **UI del orden.** El cliente muestra "Tu turno" o "Esperando a <nombre>" y
  puede enseñar la cola de próximos turnos; no es imprescindible para la v1.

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
- **Visión, mensajes y ruido.** La vista y el campo de visión se calculan
  siempre para el jugador activo en el momento de dibujar o de decidir qué ve
  ese jugador. En la v1 el registro de mensajes es compartido: ambos clientes
  reciben los mismos mensajes del mundo (no hay información secreta entre
  compañeros). El ruido y los sonidos se generan una vez, sin duplicarse por
  jugador.
- **Aliados y criaturas invocadas.** Hoy se reconocen por ser "del jugador"
  (`summoner == MID_PLAYER`, checks con `you`). Se les asigna un dueño (slot 0 o
  1); los checks de lealtad/control responden al dueño y al jugador activo
  según el caso. Los aliados de J1 no obedecen a J2. Las habilidades de dios o
  hechizos que sean demasiado dependientes de un solo jugador se inventarían y
  se adaptan o se limitan en la v1, documentándolo.
- **Bolsas de expulsión y teletransportes.** Los efectos que mueven o expulsan
  al jugador (destierro, Abismo, teletransporte, huida) se revisan uno a uno en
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
- **Progresión.** Cada jugador gana su propia XP y su propio oro con lo que
  hace; no hay reparto. Los monstruos no escalan por ser dos. Los objetos del
  suelo son compartidos: el que lo coge, lo tiene (con confirmación de "esto
  es para X" más adelante si hace falta).
- **Guardado.** La partida pertenece a la cuenta del dueño. Se guarda el estado
  del mundo como hoy más las dos fichas de jugador (la ficha 0 con los tags
  actuales y la ficha 1 en un bloque adicional). Al cargar se restauran las dos
  y el planificador. Los récords/puntuación de la v1 quedan asociados al dueño
  con una marca de coop; el resumen final incluye a ambos.

### 5.5 Entrada, pantallas y transporte

- **Un solo prompt a la vez.** El proceso del juego está esperando entrada
  únicamente del cliente del jugador al que le toca. Los menús, el apuntado y
  el inventario siguen siendo código bloqueante y funcionan tal cual, porque en
  ese momento solo hay un cliente legítimo para responder. El otro cliente no
  puede mandar entrada: su vista queda congelada con el aviso "Esperando a
  <nombre>". El chat sigue yendo por el servidor Python y funciona siempre.
- **Render.** El pipeline de salida (mapa, mensajes, HUD, menús) se genera con
  el contexto del jugador activo: su vista, su inventario, su HUD. Al cambiar
  de turno, el proceso envía al cliente entrante una vista completa
  (`viewwindow` + `update_screen` + mensajes recientes) y al saliente el aviso
  de espera.
- **C++ ↔ Python.** Se mantiene un único socket por partida entre el proceso
  coop y el servidor Python, con los mensajes del juego etiquetados con el
  destinatario (`slot` 0 o 1), y la entrada etiquetada con el slot que la
  envía. El servidor Python enruta cada mensaje al navegador correspondiente y
  rechaza entrada de un slot que no es el activo. La alternativa (dos sockets)
  queda descartada por tener que duplicar el protocolo y el manejo de la
  conexión.
- **Servidor Python y cliente JS.** Cambios principales:
  - `ws_handler.py` / `process_handler.py`: una partida coop tiene dos
    conexiones jugadoras (dueño e invitado) en vez de dueño + espectadores;
    el invitado entra con un enlace o código; los mensajes con `slot` se
    enrutan a la conexión de ese slot; la entrada del invitado se reenvía al
    proceso; el resto de espectadores sigue siendo solo lectura.
  - Cliente JS (`webserver/static/scripts/`): flujo de lobby coop (crear,
    invitar, unirse, elegir personaje, listo), aviso de espera/turno propio y
    envío de teclas cuando el servidor lo permite. El cliente ya sabe pintar
    la vista de WebTiles; se reutiliza.
- **Creación de personaje y lobby.** Secuencial, porque la UI de creación es
  bloqueante: J1 elige especie/trasfondo/nombre en su pantalla, luego J2 en la
  suya; ambos ven "listo, esperando al otro" y al estar los dos arranca la
  partida. El personaje de cada uno se crea con su contexto activo.

### 5.6 Build, servidor y entorno

- Se compila el binario coop con `make WEBTILES=y` sobre Linux o WSL2. El
  servidor WebTiles y el proceso coop corren en esa misma máquina.
- Se añade un tipo de juego coop en la configuración del servidor
  (`webserver/games.d`, por ejemplo `coop.d`) que lanza el binario con el modo
  coop activado.
- Desarrollo y pruebas en esta PC: instalar WSL2 con Ubuntu, dependencias de
  compilación y Python (Tornado, PyYAML, etc.), compilar y jugar en local con
  dos ventanas de navegador. Para jugar con otra persona fuera de la red local
  hará falta un VPS Linux o un túnel; no es parte de la v1 del software.
- Tests: los Catch2 existentes deben seguir pasando; se añaden tests unitarios
  del planificador (orden de turnos, energía, equivalencia con un jugador) y
  pruebas manuales guiadas con dos navegadores.

## 6. Hitos

Cada hito tiene un criterio de salida; el plan detallado de tareas se escribe
aparte, tras aprobar este diseño.

- **M0. Entorno y build base.** WSL2 Ubuntu con toolchain y dependencias;
  compilar WebTiles sin cambios y jugar una partida de un jugador en local;
  ejecutar los tests Catch2. Sin esto no se puede probar nada.
- **M1. Motor con contexto activo.** `players[2]`, `you` como jugador activo,
  `ScopedActivePlayer`, estado de control mínimo por jugador. Criterio: el modo
  de un jugador se comporta igual y los tests pasan.
- **M2. Prototipo local de dos personajes.** Planificador por iniciativa con
  monstruos, dos personajes en la misma partida, objetivo de monstruos y efectos
  a ambos, escaleras, muerte y guardado, todo en un solo cliente/teclado
  (hotseat local, sin red). Criterio: se puede jugar una partida coop entera en
  local sin bloqueos ni corrupción; es el punto de go/no-go.
- **M3. Transporte coop en WebTiles.** Dos slots por partida, lobby con
  invitación, enrutado de entrada y salida por slot, vista propia por cliente y
  aviso de espera. Criterio: dos ventanas de navegador en la misma máquina
  juegan una partida coop.
- **M4. Reglas coop completas.** Creación de los dos personajes, inicio,
  escaleras y transiciones revisadas, muerte y fin de partida, guardado/carga
  de la partida coop y reconexión de un cliente caído.
- **M5. Pulido.** HUD del compañero, indicador de turno/orden, espectadores de
  una partida coop, documentación de limitaciones conocidas y ajustes de
  usabilidad.

## 7. Riesgos

- **Estado global oculto que rompa el contexto intercambiable.** Mitigación:
  M1 pronto, auditoría de estáticos y `you` fuera de `player`; el prototipo
  local M2 es el punto de control.
- **Monstruos y efectos con `you` (más de mil usos en `mon-*.cc`).**
  Mitigación: inventario por rutas, `ScopedActivePlayer`, y en la v1 simplificar
  o bloquear lo que no se pueda adaptar con seguridad.
- **Transiciones de nivel y ramas especiales.** Mitigación: inventario y
  decisión por transición; bloquear en coop lo dudoso.
- **WebTiles multijugador.** Mitigación: hito M3 aislado, con el servidor
  corriendo en local; el motor no depende del transporte.
- **Alcance.** Es un proyecto de meses. Mitigación: hitos con criterio de
  salida y M2 como go/no-go; si M2 no sale, replantear el producto (por
  ejemplo, quedarse en el coop de personaje compartido).

## 8. Decisiones tomadas por el asistente (corregibles)

- Turnos alternos ordenados por la iniciativa real del juego (energía y
  velocidad), con jugadores y monstruos en la misma cola. Pedido por el
  usuario; el detalle de desempates es decisión del asistente.
- Dos jugadores; arquitectura preparada para N pero sin UI para más.
- Mapa recordado compartido y registro de mensajes compartido.
- Muerte de cualquiera termina la partida en la v1.
- Las escaleras mueven a los dos; las transiciones que separarían al equipo se
  bloquean o adaptan.
- Sin escalado de monstruos; XP y oro individuales; objetos del suelo para el
  que los coja.
- Transporte solo por WebTiles en navegador; hosting en WSL2/Linux.
- El modo de un jugador no cambia.

## 9. Preguntas abiertas

- ¿Hay alguna preferencia sobre el hosting para jugar con otra persona: WSL2 en
  esta PC con túnel, o un VPS Linux? (No cambia el diseño del software, sí el
  hito M0.)
- ¿La partida debe poder continuar si uno de los dos muere (el otro sigue solo
  o se revive)? La propuesta es que no en la v1.
- ¿Qué pasa si un jugador se queda desconectado mucho tiempo: pausa indefinida
  hasta que vuelva, o el dueño puede cerrar la partida? La propuesta es pausa
  con opción del dueño a cerrar y guardar.

## 10. Lo que queda para el plan

- Inventario detallado de usos de `you` por área (objetivos de monstruos,
  efectos, aliados, transiciones) para convertirlos en tareas concretas.
- Diseño de los cambios de protocolo WebTiles (campos nuevos, mensajes de
  lobby) y de la UI coop.
- Orden de tareas dentro de cada hito, con sus pruebas.
