cmake_minimum_required(VERSION 3.20)
project(VoxelWorld VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================================
# RUNTIME DE C++ ENLAZADO ESTÁTICAMENTE
# ============================================================================
# Sin esto, el .exe depende de MSVCP140.dll, VCRUNTIME140.dll y
# VCRUNTIME140_1.dll, que solo están presentes si el usuario tiene instalado
# el "Visual C++ Redistributable". En un PC limpio el juego no arranca: se
# cierra al instante y sin mensaje de error.
#
# Enlazando el runtime dentro del ejecutable, la carpeta del juego funciona
# tal cual en cualquier Windows 10/11 x64, sin instalar nada.
#
# Coste: el .exe crece unos 100-200 KB. A cambio, la distribución es
# autocontenida.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ============================================================================
# DETECTOR DE CORRUPCION DE MEMORIA, SOLO EN DEBUG
# ============================================================================
# El motor es C++ con punteros crudos: los chunks viven en un pool que los
# recicla, las mallas se pasan entre hilos, y varias estructuras se indexan a
# mano. Un uso tras liberar o un desbordamiento de un byte no da un error
# claro, da un cuelgue raro media hora despues -- o peor, no da nada hasta que
# le pasa a un jugador.
#
# /fsanitize=address instrumenta cada acceso y avisa EN EL SITIO, con pila.
# Va solo en Debug: en Release el coste (2-3x mas lento) no tiene sentido.
#
# Ojo: ASAN de MSVC no se lleva con el runtime enlazado estaticamente en
# algunas versiones. Si Debug deja de enlazar, quitar esta linea es
# inofensivo -- Release no la usa.
if (MSVC)
    add_compile_options($<$<CONFIG:Debug>:/fsanitize=address>)
    # ⭐ SIMBOLOS TAMBIEN EN RELEASE (2026-12-05). /Zi solo escribe el .pdb
    # aparte: el codigo maquina es el mismo (/OPT:REF e /OPT:ICF devuelven lo
    # que /DEBUG desactivaria). Sin ellos el perfilador por muestreo
    # (src/Muestreo.h) y los volcados de un fallo solo ven direcciones.
    add_compile_options($<$<CONFIG:Release>:/Zi>)
    # main.cpp con simbolos pasa del limite de secciones de un .obj (C1128).
    # /bigobj solo cambia el formato del archivo objeto, no el codigo.
    add_compile_options(/bigobj)
    add_link_options($<$<CONFIG:Release>:/DEBUG:FULL> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()

# Output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Find OpenGL
find_package(OpenGL REQUIRED)

# GLFW
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(external/glfw)

# Include directories
# Ya no hay carpeta include/: sus cabeceras eran codigo muerto y las que
# quedaban vivas viven en src/ junto a lo que las usa.
include_directories(
    ${PROJECT_SOURCE_DIR}/external
    ${PROJECT_SOURCE_DIR}/external/stb
)

# Source files
set(SOURCES
    src/main.cpp
    src/SaveSystem.cpp
    src/Profiler.cpp
)

# ============================================================================
# EL ICONO DEL EJECUTABLE (solo Windows)
# ============================================================================
# VoxelWorld.rc incrusta VoxelWorld.ico dentro del .exe, que es lo que hace
# que el juego se vea con el bloque de pasto en el Explorador y en la barra de
# tareas -- sin tener que arrancarlo.
#
# El icono de la VENTANA es otra cosa y se pone en tiempo de ejecucion con
# glfwSetWindowIcon (ver main.cpp). Hacen falta los dos.
#
# Los dos archivos los genera `tools/generar_icono.py` a partir de las
# texturas reales del pasto. Si no existen, el build sigue: se omite el
# recurso y el .exe se queda con el icono por defecto.
if(WIN32 AND EXISTS "${PROJECT_SOURCE_DIR}/VoxelWorld.rc")
    list(APPEND SOURCES VoxelWorld.rc)
endif()

# Executable (WIN32 elimina la ventana de consola en Windows)
add_executable(VoxelWorld WIN32 ${SOURCES})

# ============================================================================
# VERSIÓN DESDE GIT (regenerada en cada build)
# ============================================================================
# La versión que se ve en pantalla sale de git (v1.0.0-r<commits>.<hash>), así
# que cada commit produce un número distinto y se sabe exactamente qué binario
# está corriendo. Un custom target la regenera ANTES de compilar en cada build,
# no solo al configurar; copy_if_different evita recompilaciones inútiles.
set(VERSION_HEADER_DIR ${CMAKE_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${VERSION_HEADER_DIR})
add_custom_target(gen_version
    COMMAND ${CMAKE_COMMAND}
        -DSRC_DIR=${PROJECT_SOURCE_DIR}
        -DOUT_DIR=${VERSION_HEADER_DIR}
        -P ${PROJECT_SOURCE_DIR}/cmake/GenerateVersionHeader.cmake
    COMMENT "Generando Version.h desde git"
    VERBATIM
)
add_dependencies(VoxelWorld gen_version)
target_include_directories(VoxelWorld PRIVATE ${VERSION_HEADER_DIR})

# Link libraries
target_link_libraries(VoxelWorld PRIVATE
    glfw
    ${OPENGL_LIBRARIES}
)

# ============================================================================
# TESTS
# ============================================================================
# La logica que protege los datos del jugador (compresion, paletas, nombres de
# mundo) se puede probar sin arrancar OpenGL. doctest va vendorizado en
# external/doctest para que el build siga funcionando sin red.
enable_testing()
# Herramienta para convertir modelos (ver tools/convertir_jugador_glb.py).
add_executable(decimar_malla tools/decimar_malla.cpp)
add_executable(extraer_video tools/extraer_video.cpp)

add_subdirectory(tests)

# Windows specific
if(WIN32)
    target_compile_definitions(VoxelWorld PRIVATE _CRT_SECURE_NO_WARNINGS)
    # winmm: API waveOut usada por el mezclador de audio (src/audio/AudioMixer.h)
    target_link_libraries(VoxelWorld PRIVATE winmm)
    # Usar subsistema Windows pero mantener main() en lugar de WinMain()
    target_link_options(VoxelWorld PRIVATE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
endif()
