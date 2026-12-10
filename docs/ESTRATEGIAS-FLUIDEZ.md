# ⭐ 100 estrategias para que Voxel World vaya fluido (objetivo 200 FPS)

PEDIDO (2026-12-05): "inventa 100 estrategias para que todo vaya fluido y en 200 fps [...] el jugador debe poder ver muchisimo como el ojo humano pero no gaste mas recursos, que entre mas lejos este la vista, mas difuminado y lejano es [...] radio de 32 [...] por niveles de circulos de optimizacion y carga".

Estado de cada una (sin inventar numeros; donde hay medida se cita):

- **HECHO HOY**: implementada en esta sesion.
- **YA EXISTIA**: el motor ya la tenia (se cita donde).
- **PENDIENTE**: disenada, no implementada; el orden de la lista es el de prioridad.

Maquina de referencia: i7-8665U (4C/8T) + Intel UHD 620. MEDIDO en la linea base (banco de vuelo de 60 s, distancia 6): 46-52 FPS, swap 9-12 ms (limite: la GPU), mallaMed 66.8 ms.

> **Sobre "que carguen en 1 nanosegundo"**: un nanosegundo son ~2 instrucciones de CPU y un chunk tiene 65.536 celdas. No es fisicamente posible. Lo alcanzable, y lo que de verdad cuenta, es que **el jugador nunca vea un chunk cargandose**. A eso apuntan las estrategias 21-40.

## A. Circulos de distancia (anillos) y lo lejano "difuminado"
1. **YA EXISTIA**: anillos de prioridad R0-R4 para cargar (render/PrioridadChunk.h).
2. **HECHO HOY**: radio real maximo de 28 a **32 chunks** (DistanciaVision.h, PerfilRendimiento.h). La barra 100 carga 32.
3. **YA EXISTIA**: niebla calibrada con el radio REAL (fogEnd = radio × 0.98). Lo lejano se difumina en el color del horizonte.
4. **YA EXISTIA**: inicio de niebla que baja con la distancia (0.75 → 0.28 del radio): cuanto mas lejos miras, mas aire hay entre tu y el horizonte, como el ojo humano (perspectiva atmosferica).
5. **YA EXISTIA**: los chunks casi del todo tapados por la niebla (>90 %) no se dibujan.
6. **YA EXISTIA**: la niebla se abre despacio (4 s) y se cierra rapido (0.6 s). Nunca se ve el borde de lo cargado.
7. **HECHO HOY**: mata de pasto con 3 planos cerca (<24 bloques) y 2 lejos.
8. **YA EXISTIA**: copa del ocote en 20, 7 o 4 mechones segun la distancia.
9. **PENDIENTE**: anillos 17-32 servidos por un **almacen LOD ligero**: alturas y color por columna, sin luz por voxel. Hoy, a 32, un chunk completo pesa ~256 KB solo de luz (`lightData` denso de 16×512×16 × 2 B), unos 0.85-1.0 GB en total. Es la siguiente gran pieza.
10. **PENDIENTE**: malla LOD de lejos con un vertice cada 2 o 4 bloques (geomipmapping por anillo).
11. **PENDIENTE**: impostores de arbol (una tarjeta) mas alla de 12 chunks.
12. **PENDIENTE**: niebla de altura (valles mas brumosos que cumbres).
13. **PENDIENTE**: desaturacion y tinte azul por distancia en el shader de terreno: perspectiva aerea completa, no solo niebla.
14. **PENDIENTE**: usar `simplificarVegetacion`/`distanciaSimplificado` (DistanciaVision.h). Estan escritas y nadie las llama.
15. **PENDIENTE**: el skybox de montanas lejanas, pintado del heightmap real cada N minutos.
16. **PENDIENTE**: menos texturas a lo lejos (mipmap bias por anillo).
17. **PENDIENTE**: sombras y luz suave solo en R0-R1.
18. **PENDIENTE**: agua lejana sin animacion de ondas.
19. **PENDIENTE**: fauna dibujada solo hasta el radio de animales, con LOD (el pecari ya lo hace: LOD0/LOD1).
20. **PENDIENTE**: particulas y precipitacion con radio propio (8-12 bloques).

## B. Que lo cercano este listo antes de que llegues
21. **YA EXISTIA**: prediccion por velocidad: un cono de 40° hacia donde vas, con 1.5 s de anticipacion y hasta 5 chunks.
22. **YA EXISTIA**: un cono de 50° hacia donde miras.
23. **HECHO HOY**: el **mallado** tambien se adelanta: dentro de su anillo, lo de delante cuenta como si estuviera hasta un 45 % mas cerca. Antes solo lo hacia la generacion.
24. **YA EXISTIA**: lo que toca el jugador (un bloque puesto o roto) gana a todo.
25. **YA EXISTIA**: R0 (tu chunk y sus 8 vecinos) siempre primero.
26. **YA EXISTIA**: recarga urgente de 12 s al teletransportarse o entrar al mundo.
27. **PENDIENTE**: prediccion por camino (si vas por un rio o un sendero, cargar a lo largo del camino).
28. **PENDIENTE**: precarga del destino de un portal o cama antes del salto.
29. **PENDIENTE**: cancelar trabajo de chunks que quedaron detras a alta velocidad (hoy solo se descartan al descargar).
30. **PENDIENTE**: cola de generacion de 64 → dinamica segun la velocidad.
31. **PENDIENTE**: mallar primero las subcapas visibles (la superficie) y despues las cuevas.
32. **PENDIENTE**: malla provisional sin luz suave para los chunks nuevos y lejanos, refinada despues.
33. **YA EXISTIA**: costuras provisionales: el chunk sin vecinos se dibuja y se salda despues.
34. **PENDIENTE**: guardar en disco la malla de los chunks ya visitados (cache de malla).
35. **YA EXISTIA**: cache de chunks descargados en RAM (`chunkCache`).
36. **PENDIENTE**: comprimir en RAM los chunks del cache (la paleta ya lo hace con los bloques; la luz no).
37. **PENDIENTE**: luz dispersa por subchunk (16³) en vez de densa por columna: recorta ~80 % la RAM de la luz.
38. **PENDIENTE**: generacion por columnas de subchunk, empezando por la de la superficie.
39. **PENDIENTE**: hilos de generacion a 3 en CPUs de 8 hilos (hoy son 2).
40. **PENDIENTE**: prioridad de hilo baja para los workers (el hilo principal nunca espera).

## C. Mallado (CPU)
41. **HECHO HOY**: memoizar los predicados puros de bloque (`isCrossSprite`, `isBlockOpaque`, `esNivelParcial`). El perfilador los mostraba entre las funciones mas vistas.
42. **HECHO (sesion anterior)**: rejilla de tinte precalculada (antes se pedia el bioma de cada vecino al generador).
43. **HECHO (sesion anterior)**: `alignas(64)` en las balizas de los workers (sin false sharing).
44. **PENDIENTE**: greedy binario: mascaras de 64 bits por fila y fusion con operaciones de bits (RHCE §9).
45. **PENDIENTE**: vectores por textura en un `vector` plano con indice de capa, no en `std::map`.
46. **PENDIENTE**: reservar la memoria de las mallas con el tamano del frame anterior del mismo chunk.
47. **PENDIENTE**: saltar subchunks enteramente de aire o enteramente macizos y rodeados.
48. **PENDIENTE**: copiar el borde de los vecinos una vez por chunk, no consulta por consulta.
49. **PENDIENTE**: emitir ya en el formato intercalado de 24 B (sin el paso `entrelazar`).
50. **PENDIENTE**: tabla de "forma" por tipo de bloque (cubo, sprite, compuesto, nivel) para un `switch` en vez de cadenas de `if`.

## D. Luz
51. **PENDIENTE**: luz incremental en `setBlock` (BFS de subida y bajada local). MEDIDO: ~210 µs por bloque hoy.
52. **PENDIENTE**: no recalcular la luz de cielo de una columna si el bloque cambiado esta por debajo del techo.
53. **PENDIENTE**: luz suave (AO) precalculada por vertice en el mallado y reutilizada.
54. **PENDIENTE**: lotes de `setBlock`: una propagacion por tick, no una por bloque.
55. **YA EXISTIA**: coser la luz entre chunks (`coserLuzEntre`).

## E. GPU y dibujado
56. **YA EXISTIA**: un VBO por chunk y un array de texturas: 1-3 draw calls por chunk.
57. **YA EXISTIA**: frustum culling con la altura real del terreno.
58. **YA EXISTIA**: orden de delante a atras (early-Z).
59. **HECHO (sesion anterior)**: grabadora de modo inmediato con lotes (UI y texto): 156 pedidos → 88 draws. Es la base para Vulkan.
60. **HECHO (sesion anterior)**: cielo a media resolucion adaptativa.
61. **HECHO (sesion anterior)**: textura de ruido de nubes de 128².
62. **PENDIENTE**: occlusion culling por cuevas (grafo de visibilidad entre caras de subchunk, al estilo de los motores voxel).
63. **PENDIENTE**: consultas de oclusion por GPU para chunks grandes detras de montanas.
64. **PENDIENTE**: `glMultiDrawArrays` de todos los chunks opacos en una llamada.
65. **PENDIENTE**: vertices comprimidos de 12 B (posicion en 16 bits relativa al chunk).
66. **PENDIENTE**: indices compartidos para quads (GL_TRIANGLES indexado en vez de GL_QUADS).
67. **PENDIENTE**: backend Vulkan (etapa 2 del plan; necesita el SDK, se pide antes de instalarlo).
68. **PENDIENTE**: resolucion dinamica del mundo 3D (75-100 %) cuando la GPU no llega.
69. **PENDIENTE**: alfa a cobertura (MSAA) para la hierba en vez de alpha test, si hay MSAA.
70. **PENDIENTE**: separar las matas de pasto en un lote que se pueda saltar a distancia en el render (LOD sin remallar).

## F. Hilo principal y tiempo de frame
71. **HECHO (sesion anterior)**: limitador de FPS que duerme hasta 1.2 ms antes y luego cede.
72. **HECHO (sesion anterior)**: 200 FPS por defecto, 60 en pausa.
73. **YA EXISTIA**: presupuestos por frame para generar, mallar y subir.
74. **YA EXISTIA**: regulador adaptativo de distancia por FPS.
75. **PENDIENTE**: quitar `getenv` del bucle (MEDIDO: 0.7 % del hilo principal por el modo banco).
76. **PENDIENTE**: sacar del hilo principal el ruido (`fbmSimplex2D`, MEDIDO 1.7 %) de la precipitacion y el bioma.
77. **PENDIENTE**: fauna a 30 Hz con interpolacion visual a 200 Hz.
78. **PENDIENTE**: subir mallas con `glBufferSubData` en un anillo de buffers persistente.
79. **PENDIENTE**: guardar el mundo en un hilo aparte (hoy el guardado puede costar decenas de ms).
80. **PENDIENTE**: medir con el perfilador cada version (VW_MUESTREO=1) y no aceptar regresiones.

## G. Memoria
81. **YA EXISTIA**: paleta por subchunk de 16³ (los uniformes ocupan casi nada).
82. **YA EXISTIA**: pool de chunks reciclados.
83. **PENDIENTE**: luz dispersa por subchunk (ver 37).
84. **PENDIENTE**: liberar la malla de CPU tras subirla a la GPU.
85. **PENDIENTE**: tope de RAM que baja el radio antes de que la maquina pagine.

## H. Simulacion (agua, fauna, fisica)
86. **YA EXISTIA**: agua por regiones dormidas de 16³ (VHFE): solo trabaja lo que se mueve.
87. **YA EXISTIA**: pecaries deterministas: no se guardan, se re-derivan.
88. **HECHO HOY**: los colibries, con el mismo principio: sin guardar, como mucho 8 y solo cerca del jugador.
89. **PENDIENTE**: fisica de entidades a 60 Hz fija con interpolacion.
90. **PENDIENTE**: cuadricula espacial para colisiones entre animales.

## I. Percepcion: que se sienta fluido aunque cueste
91. **PENDIENTE**: aparicion con fundido de los chunks nuevos (alfa 0 → 1 en 0.3 s) en vez de golpe.
92. **PENDIENTE**: desenfoque de movimiento suave solo al correr y volar.
93. **YA EXISTIA**: inercia de la niebla (el horizonte no salta).
94. **PENDIENTE**: tiempo de frame estable (frame pacing) por encima de FPS altos irregulares: el 1 % bajo importa mas que la media.
95. **PENDIENTE**: mostrar en el F3 el P50, P95 y P99 de frame y de malla.

## J. Medir para no mentir
96. **YA EXISTIA**: modo banco reproducible (VOXELWORLD_BENCH_*: mundo, posicion, hora, distancia y vuelo).
97. **HECHO (sesion anterior)**: perfilador por muestreo con simbolos en Release.
98. **PENDIENTE**: banco automatico con las mismas condiciones en cada version y tabla de antes/despues en docs/.
99. **PENDIENTE**: test de regresion de rendimiento (malla de un chunk fijo por debajo de X ms en la maquina de referencia).
100. **PENDIENTE**: banco del radio 32 (RAM, FPS, 1 % bajo) antes de subirlo por defecto. Hoy es opcional, con la barra al maximo.
