# El motor grafico: de OpenGL fijo a Vulkan, por etapas

PEDIDO (2026-12-05): "actualiza el motor grafico para vulkan y sea mas eficiente
y mucho mas manejable y optimizado". Decidido con el jugador: **por etapas**,
cada una compila, se prueba y no rompe nada; OpenGL queda siempre de respaldo.

## Lo medido antes de tocar nada

| Que | Cuanto |
|---|---|
| Llamadas OpenGL en `src/` | 3.613 (3.265 en `main.cpp`) |
| `glBegin`/`glEnd` | 161 |
| `glVertex2f`/`glVertex3f` | 1.319 (uno por vertice, cada uno al driver) |
| `glColor3f`/`glColor4f` / `glTexCoord2f` | 511 / 158 |
| Listas de OpenGL | 2 (iconos de items, `GL_COMPILE`) |
| GPU de referencia | Intel UHD 620: OpenGL 4.6 compat, Vulkan 1.3 (`vulkan-1.dll` presente) |
| Cuello de botella real (log) | el CIELO, 11-16 ms de ~17: relleno de pixeles, no llamadas |

Conclusion de arquitecto: Vulkan **no** abarata el relleno de pixeles (eso se
ataco aparte: ruido de nubes en textura y cielo a resolucion variable). Lo que
Vulkan da es CPU: menos coste por llamada, varios hilos grabando, control del
cuadro. Para aprovecharlo, el juego primero tiene que dejar de hablar "OpenGL
de 1997" en 3.000 sitios.

## Etapa 1 — la costura (HECHA, sin compilar aun)

`src/render/Inmediato.h` + `src/render/InmediatoGL.h`.

- Todo `glBegin/glVertex/glColor/glTexCoord/glEnd` del juego pasa por un
  **grabador** que lo convierte en listas de vertices (`Vertice`: posicion,
  UV, color) con su topologia. Sin tocar ninguna de las 161 llamadas: siete
  macros las desvian.
- Lote grande -> un `glDrawArrays`; lote pequeno (<= 16 vertices) -> tal cual.
- `Grupo`: junta en UNA llamada los lotes seguidos (el texto: una frase = un
  dibujo, no uno por letra). Solo en bucles verificados que no cambian estado.
- Exactitud: el color "actual" del API queda igual que tras un `glEnd` real;
  `glPopAttrib` (si guardo `GL_CURRENT_BIT`) y las listas obligan a releerlo;
  mientras se graba una lista todo va directo (si no, se hornearia el tinte).
- `VW_SIN_LOTES=1` lo apaga entero (comparar caminos, o red de seguridad).
- Registro: `[LOTES](por cuadro) pedidos= dibujos= vertices= lecturas=`.
- Pruebas: `tests/test_inmediato.cpp` (12 casos, backend falso, sin GPU).

## Etapa 1b — el estado (siguiente)

Lo que falta para que un backend que NO sea OpenGL pueda dibujar lo mismo:

1. **Matrices**: `glMatrixMode/glPushMatrix/glTranslatef/glRotatef/glOrtho...`
   a una pila propia (`Render::Matrices`). OpenGL las sigue recibiendo; Vulkan
   las leera como push constants.
2. **Estado fijo**: mezcla, profundidad, prueba alfa, niebla, textura atada,
   grosor de linea -> un `EstadoRender` comparable (hash). En Vulkan, cada
   combinacion distinta es un *pipeline*, cacheado.
3. Los dos pases con shader propio (terreno y nubes) ya usan arrays: solo
   cambian de "puntero de OpenGL" a "buffer del backend".

## Etapa 2 — backend Vulkan (despues de 1b)

- Requiere el **Vulkan SDK** (cabeceras + `glslc` para compilar shaders a
  SPIR-V). GLFW ya trae `glfwCreateWindowSurface`.
- Seleccion al arrancar: Vulkan si el dispositivo lo da, si no OpenGL. Opcion
  en RENDIMIENTO para forzarlo.
- Cuadro: 2 en vuelo, swapchain MAILBOX (o FIFO con VSYNC), un buffer de
  vertices en anillo mapeado para todo lo inmediato (los CUADROS se dibujan
  con un indice fijo 0-1-2 0-2-3), terreno en buffers de dispositivo subidos
  desde los hilos de mallado (lo que hoy hace `integrarMallasDeWorkers`).
- Orden de migracion: terreno opaco -> agua -> cielo/nubes -> HUD/menus
  (por el grabador) -> entidades y mano. En cada paso se compara el [FPS] y
  una captura con el camino OpenGL.
