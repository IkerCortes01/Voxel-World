# Pendientes técnicos

> Documento vivo. Origen: auditoría de ingeniería del 2026-08-08
> (`AUDITORIA-INGENIERIA-2026-08-08.md`) más lo descubierto durante la
> ejecución de su plan de acción, completado el 2026-08-10. Los 10 hallazgos
> críticos y el plan de acción original están **cerrados**; esto es lo que
> queda, verificado contra el código actual (no contra recuerdos de la
> auditoría).
>
> Última revisión: **2026-08-22**. Se recorrió el código entero otra vez. Se
> cerraron la durabilidad del guardado (3.5), el barrido de archivos muertos
> (2.1) y el bug del caché de chunks (registro nº 5), y se corrigió la cifra
> de líneas de `main.cpp`, que llevaba tiempo desfasada. Lo nuevo que salió
> está en la sección **3-bis**.

Cada punto lleva: dónde está, por qué importa y esfuerzo estimado.

---

## 1. Arquitectura (el frente grande)

### 1.1 Desmonte del monolito — EN CURSO, largo plazo
`src/main.cpp` tiene **26.653 líneas** (medido 2026-08-22; el documento decía
14.853, cifra que se quedó vieja hace tiempo). Dentro, `class World` son ~9.200
líneas y `buildChunkMesh` sola ~3.100. Extraídos hasta ahora: `BlockType.h`,
`WorldName.h`, `Inventory.h` (con tests). Orden sugerido para seguir, de menor
a mayor acoplamiento:

1. `CraftingSystem` (línea ~3323) — como Inventory, es lógica pura testeable.
2. `SoundManager` (~530) y `TextureManager` (~2120) — autocontenidos, pero
   tocan waveOut/OpenGL: extraer sin test unitario, protegidos por smoke test.
3. Ruido/terreno restante en main.cpp.
4. UI/menús (los `render*Screen` y sus handlers de click).
5. `World` al final, dividido en ChunkStore + Mesher + WorldRenderer +
   Persistence (hoy es una God Class de ~4.500 líneas con ≥10
   responsabilidades).

Regla: una clase por commit, compilar + tests + arrancar el juego en cada paso.

### 1.2 Estado global
`g_gameState` se usa desde funciones libres por todo el árbol; `GameState`
mezcla ~90 campos de modelo y de UI. Va cayendo solo conforme avance 1.1
(inyectar por parámetro al extraer). No intentar un big-bang.

### 1.3 Tabla de datos de bloques
Añadir un bloque hoy toca **7 switches** (`case BLOCK_STONE` aparece en 7
sitios: textura, drops, dureza, transparencia…). Una tabla `BlockInfo[]`
indexada por el enum convierte "añadir un bloque" en añadir una fila.
Esfuerzo: medio. Valor: alto si se van a añadir bloques.

---

## 2. Código muerto

### 2.1 Barrido de archivos — ✅ HECHO (2026-08-22)

Borrados tras verificar uno por uno que no tenían un solo uso real:
`ObjectPool.h` (incluido, cero instanciaciones), `AdaptiveQuality.h`,
`include/ImprovedSaveSystem.h`, `include/PerformanceGuarantee.h`,
`include/RenderOptimizations.h` (los cuatro sin ni un `#include`), y
`include/ChunkSystem.h` + `src/ChunkSystem.cpp` — un sistema de chunks
completo que se compilaba en cada build para que main.cpp usara una línea
suya (registrar un callback que solo leía su propio MeshBuilder, al que no
llamaba nadie). La carpeta `include/` desaparece: solo tenía cabeceras
muertas. Total: ~3.240 líneas fuera.

### 2.2 Iluminación global obsoleta — ✅ HECHO (2026-10-27)

Borrado entero (~570 líneas): el hilo, la cola, el torchlight y la tabla
`getBlockEmission`, donde la piedra figuraba como bloque emisor. Con él se
quitaron `Chunk::getTorchlight/setTorchlight`: ya no existe ningún camino por
el que un bloque emita luz. En el mismo cambio se corrigió el bug de "luz
rara al colocar a oscuras": `recalcularLuzLocal` empezaba cada columna con
cielo pleno aunque el borde de su caja quedara bajo un tejado o en una cueva
(ahora lo decide `luzQueEntraPorArriba`, en `src/LuzCielo.h`). Tests en
`tests/test_luz_sin_emision.cpp`.

Lo que sigue es la descripción original, como registro:

La reactivación del skylight per-chunk dejó **obsoleto el sistema de
iluminación global** que nunca llegó a usarse:

- `calculateWorldLightingThreaded()`, `calculateSkylight()`,
  `propagateSunlight()`, `propagateTorchlight()`, el BFS de `LightNode` y
  `processLightingQueue` (~570 líneas en main.cpp).
- `lightingThread` / `lightingQueue` / `lightingMutex`: el hilo se declara y
  se joinea pero ya nada lo lanza.

**Ojo, esto no es solo ruido.** `calculateWorldLightingThreaded()` recorre
`chunks` y escribe `lightData` desde un hilo propio, sin tomar ningún mutex
(`lightingMutex` está declarado y no se usa nunca), mientras el hilo
principal hace `chunks.erase` y devuelve chunks al pool. Hoy no corre porque
su llamada está comentada, pero `updateWorldLighting()` lo dispara en cuanto
cualquier chunk tenga `needsLightUpdate`: descomentar una línea reintroduce
corrupción de memoria. Borrarlo cierra esa puerta.

Esfuerzo: bajo (borrar con verificación de referencias).

---

## 3. Robustez y seguridad (restos menores)

### 3.1 `system("rmdir /S /Q ...")` en deleteWorld — main.cpp:~12802
Borra la carpeta del mundo ejecutando un comando de shell construido por
concatenación. El nombre ya pasa por la validación de `WorldName` (sin
traversal), pero sigue siendo un `system()` evitable: sustituir por
`std::filesystem::remove_all` (que además ya se usa como fallback).
Esfuerzo: bajo.

### 3.2 `saves/` relativo al directorio de trabajo — 6 usos
Los recursos (texturas/sonidos) ya se resuelven desde el exe
(`getGameRootPath()`), pero `saves/` sigue siendo relativo al CWD: lanzar el
juego desde otra carpeta crea una segunda copia de mundos. Unificar con
`gamePath("saves/")`. **Ojo**: decidir qué pasa con los mundos ya existentes
en la copia "equivocada" (¿migración al primer arranque?). Esfuerzo: bajo-medio.

### 3.3 Funciones C inseguras
16 `sprintf`, 1 `strcpy`, 1 `strcat`, y `_CRT_SECURE_NO_WARNINGS` en
CMakeLists silenciando justo esos avisos. Ninguno recibe datos de archivo hoy
(buffers locales de formato), pero migrar a `snprintf`/`std::format` y quitar
la macro cerraría la puerta. Esfuerzo: bajo, mecánico.

### 3.4 El `.vxr` no reutiliza sectores
`RegionFile` siempre apila los chunks re-guardados al final: el archivo crece
sin límite con el uso. No corrompe nada; desperdicia disco. Arreglo real:
mapa de sectores libres o compactación periódica. Esfuerzo: medio-alto.
Mitigación barata: compactar al cerrar el mundo si el desperdicio supera un
umbral.

Mitigado en parte (2026-08-22): ahora solo se guardan los chunks que el
jugador modificó, así que explorar ya no hace crecer el archivo. Lo que sigue
creciendo es re-guardar el mismo chunk muchas veces.

### 3.5 Durabilidad del guardado — ✅ HECHO (2026-08-22)
No había ni un `fflush`/`_commit`/`FlushFileBuffers` en todo `SaveSystem.cpp`:
`file.flush()` solo entrega los bytes a Windows, que los escribe cuando le
viene bien. Un corte de luz dejaba archivos del tamaño correcto llenos de
ceros. Ahora se espera al disco al cerrar la región y en los guardados
explícitos; en el guardado de cada chunk no, a propósito, porque los datos se
escriben antes que la tabla que apunta a ellos.

---

## 3-bis. Riesgos detectados y aún abiertos (revisión 2026-08-22)

Todos verificados contra el código actual, con línea. No son teóricos.

### El candado del mesher no es RAII — main.cpp, `buildChunkMesh`
`isUpdatingMesh` se toma con `compare_exchange` al entrar y se suelta en tres
puntos distintos. Cualquier excepción entre medias (un `bad_alloc` en los
vectores de vértices, por ejemplo) lo deja puesto para siempre: ese chunk no
se vuelve a mallar ni a dibujar. La red que lo salva hoy es un vigilante en
`render` que espera 60 frames y lo fuerza — un temporizador, no una garantía.
Un guard RAII elimina las tres rutas y el vigilante. Esfuerzo: bajo.

### Rebuild infinito si falta una textura — `buildChunkMesh`, final
Si `getBlockTexture` devuelve 0 de forma permanente (archivo ausente), el
chunk marca `needsRebuild` y vuelve a entrar **sin límite de reintentos**:
mesher completo + escaneo NaN de todos los vértices + VBOs nuevos, 60 veces
por segundo, para siempre. El reintento sin tope es deliberado (una textura
que falta suele ser transitoria), pero no distingue transitorio de definitivo.

### `waterLevels` — ✅ HECHO. `lavaLevels` sigue abierto
`waterLevels` **se eliminó**: el nivel del agua vive ahora dentro del ID del
bloque (`Compuesto::Agua`, familia `FAM_AGUA` en `BloqueCompuesto.h`), igual
que el estado del maguey. Con eso se cerraron los tres fallos de golpe: se
guarda con el chunk (antes el nivel se perdía al recargar y todo el agua
volvía a ser fuente), se descarga con él, y un océano ya no necesita un nodo
de `std::map` por celda.

`lavaLevels` **sigue igual** y con el mismo problema: es un `std::map` por
coordenada que nadie purga, así que crece toda la sesión y devuelve niveles
rancios al volver a una zona. El arreglo es el mismo camino — una familia
`FAM_LAVA` — y ahora hay un precedente que copiar.

### Dos tablas de drops que no coinciden
`getBlockDrops()` y `GameState::getDroppedItem()` deciden lo mismo por
separado, y minar pasa por las dos (una traduce el resultado de la otra).
Funciona por casualidad en los casos actuales. Un bloque nuevo hay que darlo
de alta en dos sitios o su drop sale mal en silencio.

### El clic del inventario ignora el scroll
El render dibuja desde `scroll*9`, pero el hit-test del clic prueba desde el
slot 0 sin restar la fila. Con el inventario desplazado, se ve una fila y se
clica sobre otra.

### `actualizarVida` corta en creativo y arrastra cuatro subsistemas
El `return` temprano por modo de juego está **antes** de procesar el pasto
tapado, las tiras en remojo, las pencas cayendo y la maduración de tunas. En
creativo esas listas nunca se vacían; y como el mesher consulta las pencas con
una búsqueda lineal, el mallado se degrada durante toda la partida.

---

## 3-ter. Rendimiento: lo hecho y lo que queda (2026-08-24)

Medido dentro de un mundo real, no en el menú. Para reproducir:

```batch
set VOXELWORLD_BENCH=Mundo 1
set VOXELWORLD_BENCH_SEGUNDOS=45
build\bin\Release\VoxelWorld.exe
```

Las cifras salen al log (`[FPS]` con desglose por fase y `[GPU]` con batches
y caras). `VOXELWORLD_BENCH_POS=x,y,z,yaw,pitch` fija la vista, que es
imprescindible para comparar dos versiones: entre dos arranques sin fijarla se
han medido de 110.000 a 625.000 caras según dónde quedara el jugador.

### Hecho

- **Agrupar los batches por textura, no por chunk** (`World::render`). Era la
  mejora grande: de ~8,4 µs a ~3,3 µs por batch, o sea `render` de 7,8-9,3 ms
  a 4,0-4,4 ms *con un 28 % más de batches*. Los 52 chunks visibles repiten
  las mismas ~20 texturas, así que recorrer por chunk rebindeaba en cada
  batch y el caché de `bindOptimized` no servía de nada.
  `VOXELWORLD_AGRUPAR=0` vuelve al camino viejo para comparar.
- **Presupuesto de mallado de 8 ms → 2,5 ms.** 8 ms era el presupuesto de un
  objetivo de 60 FPS; a 120 FPS el frame entero dura 8,3 ms. Además el
  chequeo dejaba pasar siempre un mesh entero por frame (`&& meshesBuilt > 0`),
  que era justo el que producía el tirón. Resultado: los peores frames pasaron
  de 64-88 ms a 12-16 ms y los mínimos de 11-14 FPS a 62-83.
- **Regulador adaptativo recalibrado** de 100 FPS a 120-200, y freno de
  emergencia de 80 ms a 33 ms. El umbral de subida *es* el objetivo: con el
  listón en 100 el motor gastaba todo el margen en cargar mundo más deprisa.
- **Dos `sqrtf` por chunk y por frame eliminados** (orden de mallado y radio
  de descarga), comparando al cuadrado.
- Corregido el comentario de `shouldRenderFace`, que decía que se dibujaban
  todas las caras cuando el face culling lleva tiempo activo.

### Hecho (2026-09-16, medido en Intel UHD 620 / i7-8665U, mundo de 512)

Misma vista fija (`VOXELWORLD_BENCH_POS=-10,65,-96,0,0` en `Mundo 1`),
antes → después:

- **Los chunks grabados en disco se cargan en los workers de generación**
  (`cargarChunkDeDisco`). Antes iban por el hilo principal a ~47 ms cada uno
  (3,5 de disco, 33 de `computeSkylight`), y al entrar a un mundo explorado
  se cargaban 131 seguidos: 13-20 FPS durante diez segundos. Ahora 64-75
  FPS mientras carga y ningún `[CARGA-LENTA]`.
- **`computeSkylight` acotado al techo del terreno y sembrado solo desde
  celdas frontera.** Recorría y sembraba las ~400 capas de cielo de cada
  chunk de 512. El resultado es idéntico; el coste, una fracción.
- **El mesher también se para en el techo** (`Chunk::techoTerreno`, las dos
  pasadas): mallar un chunk pasa de **83 ms a 30 ms** en el worker
  (`mallaMed` en el log `[STREAM]`, medidor nuevo).
- **Vértice de 48 → 24 bytes** (`GL_T2F_C4UB_V3F`: se quita la normal que
  nadie leía y el color pasa a 4 bytes). El entrelazado y la comprobación de
  NaN se hacen en el worker (`BatchCPU::entrelazar`), no al subir. Con las
  mismas 295.000 caras, `swap` baja de 2,5-4,4 ms a 1,4-2,0 ms.
- **El encargo de malla se mueve, no se copia,** al salir de la cola (160 KB
  de borde con el mutex cogido).
- El log `[FPS]` desglosa también el **peor frame** del intervalo.

Régimen estable en la misma vista: 109-128 FPS → **127-141**, mínimo 10-71
→ **71-100**, peor frame 14-98 ms → **10-14 ms**, 1 % low 100 → 40 ms.

#### Segunda vuelta, sobre el mesher (mismo día)

`mallaMed` desglosa ahora las tres fases en el log `[STREAM]`: `celdas`
(sprites, plantas, niveles), `greedy` y `empaque`. De **29,5 ms** por chunk
a **19-25 ms**, repartido así: celdas 8,0 → 5,6-7,9 · greedy 19,9 →
10,1-13,3 · empaque 6,0 → 3,3-4,1.

- **Foto plana de los bloques del chunk** al entrar al mesher, hasta el
  techo del terreno. Era el cambio grande: `chunk->getBlock()` hace
  comprobación de límites, división, módulo y desempaquetado de bits de la
  paleta, y el greedy lo pedía ~12 veces por celda (seis direcciones, cada
  una con su vecino). Ahora cada celda se decodifica **una** vez; los
  subchunks uniformes se rellenan de golpe sin tocar la paleta.
- **Caché de textura por (tipo, cara)** en `getBlockTextureCache`, por hilo.
  Antes cada cara visible construía un `std::string` y lo buscaba en un
  `std::map<std::string, GLuint>` comparando cadenas. El agua y el horno
  encendido siguen preguntando en directo: su textura es el cuadro de
  animación que toca.
- **`emitQuad` recuerda el último destino**: el greedy emite las caras
  agrupadas por textura, así que tres búsquedas en `std::map` más una en el
  set de giro por quad pasan a una sola al cambiar de textura.
- **`desdeMapas` recibe los mapas por valor y los vacía** (`std::move`): la
  geometría —varios MB por chunk— cambia de dueño en vez de copiarse. Era
  la mitad de la fase de empaquetado.
- **`capturarBorde` también se corta en el techo** de cada vecino: de 65.000
  lecturas por chunk encolado a unas 13.000, y en el hilo principal.

#### Tercera vuelta: un VBO por chunk (mismo día)

`[GPU]` desglosa ahora `render` en `cull`, `orden`, `opaco` y `agua`, y con
eso se vio que el pase opaco era el 95 % del coste: **9 µs por batch**.

La sospecha era que fueran los binds de textura, pero el interruptor
`VOXELWORLD_AGRUPAR` lo desmintió: agrupar por textura o no solo movía 0,8
de 4,4 ms. Los otros 3,6 eran las ~8 llamadas al driver de `glBindBuffer` +
`glInterleavedArrays`, que **había que repetir en cada batch** porque cada
uno tenía su propio buffer y los punteros de vértice cuelgan del buffer
atado al llamarlos.

Ahora la geometría de un chunk vive en **un solo buffer** y cada batch es un
rango dentro de él (`primerVertice`), así que esas llamadas se pagan una vez
por chunk y no una por batch. El pase opaco recorre por chunk en vez de por
textura; se cambia de textura más a menudo (~2 µs) a cambio de quitar el par
bind+punteros (~7 µs). El orden de los rangos —macizos antes que recortados,
y por textura— se decide **una vez al integrar la malla**, no en cada frame.
El buffer se **reutiliza** en cada remallado (`glBufferData` sobre el mismo
nombre, *orphaning*) en vez de crearlo y destruirlo.

Con la vista clavada a distancia 5 (411 batches, 302.000 caras), frente a
402 batches y 288.000 caras de antes:

| | antes | ahora |
|---|---|---|
| pase opaco | 3,62-3,70 ms | **1,74-1,91 ms** |
| `render` total | 4,4-4,8 ms | **2,4-2,9 ms** |
| µs por batch | 9,0 | **4,5** |
| FPS | 129-135 | **150-200** |

**Nuevo en el arnés de medida:** `VOXELWORLD_BENCH_DISTANCIA=N` clava la
distancia de render. Sin ella no se pueden comparar dos versiones: el
regulador reparte el rendimiento sobrante en ver más lejos, así que la
versión más rápida dibuja **más mundo** y el frame vuelve a costar igual —
medido, 35 chunks y 288.000 caras frente a 59 y 643.000 en la misma vista.
Y `[LENTO]` imprime el reparto de cualquier frame de más de 100 ms, con las
subidas a GPU que hubo: es lo que demostró que los picos de ~185 ms son del
menú y la carga inicial, no del régimen estable (peor frame 8-15 ms).

#### Cuarta vuelta: array de texturas + shader (mismo día)

**El atlas clásico no sirve en este motor, y conviene que quede escrito para
que nadie lo intente otra vez:** el greedy meshing emite UV de 0 a 7 y confía
en `GL_REPEAT` para *teselar* la textura a lo largo del quad fusionado; con
un sub-rectángulo de atlas esas UV se salen de su casilla y barren el atlas
entero.

Lo que sí vale es un **`GL_TEXTURE_2D_ARRAY`**: N capas de 16×16, una por
textura. El repetido actúa sobre s y t *dentro* de cada capa, así que el
greedy se conserva intacto. Encaja porque **todo lo que el mesher puede pedir
es 16×16**: los bloques, las cinco texturas de objetos que usan algunos
bloques, y los cuadros de animación del agua y del horno (las tiras de 64×16
ya se cortan en trozos de 16×16 al cargarlas).

Con todas las texturas en el mismo objeto, la textura deja de ser un cambio
de estado y pasa a ser **un número en cada vértice**, así que los rangos de
un chunk se funden en tres: macizo, recortado y agua.

- **El byte de la capa sale gratis.** El vértice ya gastaba un byte en el
  alfa del color, que valía siempre 1 y nunca se leyó (la transparencia sale
  de la textura). Ahora es el número de capa: el array no cuesta ni un byte
  más de tráfico de vértices, que en una gráfica integrada es lo que manda.
- **Un solo reparto de bytes para los dos caminos** (`pos | uv | rgb |
  capa`): el moderno lee cuatro atributos, el de siempre coloca los tres
  punteros de la tubería fija e ignora el byte de la capa.
- **Shader solo para el terreno.** El HUD, los menús y la mano siguen en
  fixed-function: el driver entrega un contexto **4.6 en compatibilidad**
  aunque el juego pida 2.1 (línea `[GL]` del log), así que conviven.
- **Con respaldo automático.** Si faltan las extensiones, el shader no
  compila o una textura se queda sin capa, se dibuja por el camino de
  siempre. `VOXELWORLD_ARRAY=0` lo fuerza, y es como se midió el A/B.

Medido en la misma sesión y la misma vista (distancia 5, ~302.000 caras):

| | sin array | con array |
|---|---|---|
| batches | 411 | **78** |
| pase opaco | 1,75-1,98 ms | **0,47-0,49 ms** |
| `render` total | 2,68-2,91 ms | **1,34-1,52 ms** |
| FPS | 156-161 | **195-200** |

**La trampa que costó una vuelta:** la primera versión dibujaba el terreno
entero del color del cielo. El shader replicaba la niebla con una fórmula
lineal fija, pero el motor usa también niebla exponencial, y en ese modo
`GL_FOG_START`/`GL_FOG_END` se quedan en sus valores por defecto (0 y 1): la
cuenta daba "niebla al máximo" para todo lo que estuviera a más de un metro.
Ahora el shader lee `GL_FOG_MODE` y la densidad del estado de OpenGL y
reproduce los tres modos, así que el terreno se difumina exactamente igual
que el resto del motor y no hay dos sitios donde ajustar la niebla.

### Estado y lo que queda

En estado estacionario (78 batches, 302.000 caras, distancia 5): `fis`
0,11 ms · `chunks` 0,15 ms · `render` **1,34-1,52 ms** · `swap` 3,0-3,2 ms.

El cuello vuelve a estar en la **GPU** (`swap`), que es donde debe estar: la
CPU ya no es el límite. De aquí en adelante, lo que queda es reducir trabajo
de píxel (menos sobredibujo) o de geometría, no llamadas al driver.

Las vías que quedan, por orden de rendimiento esperado:

1. **Sobredibujo.** Con el frame dominado por `swap` y ~300.000 caras a la
   vista, lo que sobra es sombrear píxeles que acaban tapados. El orden de
   cerca a lejos y el early-Z ya están; lo siguiente serían consultas de
   oclusión o un recorte por altura del terreno.
2. **El mesher sigue en 19-25 ms por chunk**, y el greedy es la mitad. Lo
   que queda dentro, por orden: la máscara se recorre entera para las seis
   direcciones aunque la capa esté vacía (un mapa de altura por columna
   permitiría saltarse las capas sin caras); la pasada por celda visita
   todas las celdas no-aire aunque estén enterradas; y los seis contadores
   atómicos globales de diagnóstico por celda no-aire
   (`g_diagBalizaCelda` y compañía) comparten línea de caché entre los tres
   workers — *false sharing* de libro, y son solo instrumentación.
3. **Bajar `RENDER_DISTANCE`** da FPS ya mismo a cambio de ver menos lejos.
   Es una decisión de diseño, no técnica, y por eso se deja sin tocar.

## 4. Calidad de build y proceso

### 4.1 Sin CI — no existe `.github/workflows/`
La verificación es manual. Un workflow mínimo de GitHub Actions (runner
Windows: configurar CMake, compilar Release, correr ctest) protege `main` en
cada push. Esfuerzo: bajo. Valor: alto.

### 4.2 `/W4` solo en los tests
El juego compila con el nivel de warnings por defecto. Subirlo a `/W4` +
`/permissive-` sacará una tanda de avisos que limpiar una vez y mantendrá el
resto a raya. Esfuerzo: medio la primera vez.

### 4.3 ASAN en Debug
`/fsanitize=address` en la config Debug para cazar corrupciones de memoria en
desarrollo. Esfuerzo: bajo (una línea de CMake), coste solo en Debug.

---

## 5. Motor y render (evolución, no deuda)

- **Torchlight y luz con color** — `LightVoxel` ya reserva los bits
  (torchlight 5b + RGB 2b×3) y `getBlockEmission()` existe con la tabla
  esbozada. Encaja como flood-fill análogo al del skylight.
- **Propagación de luz entre chunks** — hoy el gradiente se corta en la
  frontera del chunk (concesión deliberada para que los workers no toquen
  estado compartido). Solución: pasada de "costura" en el hilo principal al
  integrar un chunk, re-derramando desde los bordes de los vecinos.
- **Smooth lighting + oclusión ambiental** — interpolar la luz en los 4
  vértices de cada cara (media de las 4 celdas adyacentes) en vez de luz
  plana por cara. Es el salto visual grande que queda. Nota: reduce la
  fusión del greedy (la clave de fusión pasa a ser por vértice).
- **HUD/menús en modo inmediato** — el mundo va por VBOs; la UI sigue en
  glBegin/glEnd. Migrar cuando moleste en el profiler, no antes.
- **Shaders** — todo el render es fixed-function OpenGL 2.1. Una migración a
  shaders básicos habilitaría niebla/luz más ricas, pero es un proyecto en
  sí mismo.
- **Altura del mundo 128** — subirla toca generación, paletas, save y luz;
  hacerlo antes de que existan muchos mundos guardados o con migración.

---

## 6. Experiencia y contenido (fuera del ámbito de la auditoría)

- Font bitmap propio sin acentos ("Coloca items aqui") y UI mezclando
  español e inglés en la misma pantalla. Un atlas de fuente eliminaría
  ~1.000 líneas de `renderChar` y habilitaría tildes.
- Strings de UI hardcodeados: extraer a una tabla indexada por enum aunque
  solo haya un idioma.

---

## Celdas de varias capas ("pilas") — 2026-10-29

Una celda mixta guarda dos materiales. Con tres, `fusionarNiveles` sumaba el
tercero a la capa de arriba ("solo se estira el segundo nivel"). Ahora existe
la **pila**: hasta 3 capas por celda, cada una con su material y su altura,
pegadas de abajo arriba.

- **Sin migración.** Las celdas de 1 y 2 capas conservan sus IDs de siempre
  (nivel y mixta); `celdaDeCapas` solo usa la pila para lo que antes no cabía.
  Ningún mundo guardado cambia.
- **Rango propio**: `BLOCK_PILA_BASE = 2^28`, 9 bits por capa (6 de material
  en `tablaPila`, 3 de altura). La tabla es de **orden intocable**, como
  `tablaRelleno`: el índice viaja dentro del ID.
- **Una sola puerta**: `capasDe(celda)` / `celdaDeCapas(capas)` en
  `BlockType.h`. Todo lo que antes preguntaba `esMixto` pregunta
  `esCeldaDeCapas`, y `materialArriba`/`materialAbajo` sustituyen a
  `mixtoRelleno`/`mixtoBase` fuera del propio codificador.
- **Lo que desbloquea**: las ocho maderas (troncos y tablones) pueden pegarse
  encima de una capa; antes solo pino, encino y oyamel cabían en la mixta.
- **Límite conocido**: una cuarta capa distinta en una celda de tres hace
  crecer la de arriba (sin perder material). Hojas y horno siguen sin poder
  ser capa.

Tests: `tests/test_capas_celda.cpp`.

---

## Registro de decisiones asumidas (para no re-litigarlas)

1. **Lecturas fuera del chunk durante la generación devuelven aire.** Era la
   fuente del indeterminismo terreno-según-orden-de-exploración. Afecta ~1 de
   13 chunks en columnas de borde con decoración.
2. **La luz no cruza chunks** (ver 5). Misma familia de concesión que la 1.
3. **`add()` del inventario recorta el exceso** en vez de devolver lo
   añadido; los stacks infinitos usan centinela en `count` para no romper el
   formato de guardado. Fijado por tests.
4. **El formato de guardado de chunks no cambió** al eliminar el array
   espejo: `exportBlocks/importBlocks` reproducen el layout `[x][y][z]` byte
   a byte.
5. **El caché de chunks no es dueño de los chunks**: solo guarda punteros a
   chunks que viven en `chunks`, y por eso `evictLRUChunk` retira la entrada
   sin borrar el chunk. La contrapartida obligatoria es que **toda ruta que
   destruya un chunk tiene que hacer `chunkCache.erase`**. Faltaba justo en la
   descarga por distancia, y era la raíz de los chunks repetidos: el puntero
   volvía al pool, se reciclaba como otro chunk, y el caché lo devolvía como
   si siguiera siendo el de antes — dos claves apuntando al mismo objeto y
   doble liberación al descargarlo. Corregido 2026-08-22.
6. **Solo se guarda lo que el jugador modificó.** El mundo es determinista, así
   que un chunk intacto se regenera idéntico y escribirlo no conserva nada.
   Por eso mismo ya no se sella la versión del formato al guardar: el sellado
   asumía que un guardado completo reescribía todos los chunks, y ahora no lo
   hace. La migración de IDs viejos ocurre al cargar cada chunk.

---

## 4. Opciones en pared de 32 x 10 (2026-12-03) — SIN COMPILAR

`src/ui/Opciones.h` pasó de 16 opciones a **320**: 32 secciones (ladrillos) de
10 botones. Cada id vive en `seccion * 10 + posicion`. Cómo llegan al juego:

- Lo que se dibuja (HUD, mira, cielo, clima, sonido, velos) lee `g_opciones`
  cada frame con `opF/opSi/opN` (main.cpp, tras `g_opciones`).
- Lo demás pasa por `aplicarAjustes()` (main.cpp, junto a `opcionCambiada`):
  física del jugador, `BarrasJugador::ajustes`, `Dormir::ajustes`,
  `TemperaturaJugador::ajustes`, `Precipitacion::ajustes`,
  `Audio::ajustesPasos`, constantes de pecaríes/LOD/población y del mundo
  (cada una tiene su `X_FABRICA`). Siempre fábrica × factor; al 100 % todo
  queda como antes.
- Las teclas: `rehacerTeclas()` traduce la tecla pulsada a la de fábrica de
  su acción en `keyCallback`, después de los campos de texto.

Pendiente: compilar, correr `tests/test_opciones.cpp` (reescrito para 32 x 10)
y probar en el juego cada sección.

## 5. Rendimiento: 100-200 FPS por defecto (2026-12-05) — SIN COMPILAR

Medido en `%LOCALAPPDATA%\VoxelWorld\log.txt` (Intel UHD 620): ~40 FPS, y de
~17 ms por cuadro, **11-16 ms eran del cielo** ([TRAMOS] cielo=); el terreno
opaco, 0,5 ms. Cambios:

- `render/NubesGL.h`: el ruido de las nubes sale de una textura de 128x128
  precalculada (2 lecturas) en vez de 8 hashes con seno por pixel.
- `render/CieloBarato.h`: la resolucion del cielo se regula sola (mitad o
  tercio) segun lo que cuesta (`regular`, umbrales 3 ms / 1 ms).
- Opciones: LIMITE DE FPS de fabrica 200 (clave nueva `limite_fps`), FPS
  MINIMO 100 (ya estaba), FPS EN PAUSA 60 (no en la pantalla de carga).
- Limitador: duerme hasta 1,2 ms antes y apura con `yield` (si no, a 200
  caia en ~170).

Pendiente: compilar y comparar el [TRAMOS] cielo= y el [FPS] con el log de
antes. Si sigue por debajo de 100, lo siguiente es la fase `chunks` (~3 ms).

## 6. Motor grafico hacia Vulkan, etapa 1 (2026-12-05) — SIN COMPILAR

Ver `docs/MOTOR-GRAFICO.md`. Grabador de dibujo inmediato (`render/Inmediato.h`,
`render/InmediatoGL.h`), texto en una llamada por frase, linea `[LOTES]` en el
registro, `tests/test_inmediato.cpp`. Pendiente: compilar, probar, comparar el
[FPS] con y sin `VW_SIN_LOTES=1`, y despues la etapa 1b (matrices y estado).
## 7. Fluidez, pasto 3D, colibri, HUD y selector (2026-12-05)
PEDIDO: chunks fluidos, radio 32 por anillos, 100 estrategias, carga anticipada, colibri, HUD mas grande, selector de mundos, bug de texturas que giraban al colocar bloques, pasto 3D con helechos en lugar de la hierba alta.
- Las 100 estrategias, con su estado (HECHO / YA EXISTIA / PENDIENTE), estan en docs/ESTRATEGIAS-FLUIDEZ.md.
- **Bug de texturas**: el giro salia de la esquina del quad fusionado por el greedy. Ahora sale de la posicion del bloque (FaceCell::giro) y entra en la comparacion del greedy.
- **Pasto 3D**: render/MataPasto.h genera la textura (paleta MEDIDA de las dos fotos de referencia) y los planos de cada mata. La hierba alta (ID 15) ya no se siembra, sale del catalogo y pasa a aire al cargar un chunk (BlockCompat::sinHierbaAlta).
- **Colibri**: fauna/Colibri.h trae generador, IA (estados y costes de 21_COLIBRI_IA.json) y mallas OBJ con atlas.
- **HUD**: 150 % por defecto, con la clave nueva `tamano_hud`.
- **Selector**: fondo vivo del menu, "ULTIMA VEZ", el elegido late, y una linea de ayuda.
- **Radio**: tope real 32. El mallado ahora prioriza lo que queda delante.
- PENDIENTE: almacen LOD para los anillos 17-32 (la RAM de la luz densa es el limite) y luz incremental.
