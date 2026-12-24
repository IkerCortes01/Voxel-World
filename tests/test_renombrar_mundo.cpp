#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// ============================================================================
// RENOMBRAR UN MUNDO CAMBIA EL NOMBRE Y NADA MAS
// ============================================================================
// BUG REPORTADO: al renombrar un mundo y guardar, el nombre nuevo no se veia
// al instante. Con una condicion explicita: que la INFORMACION del mundo no
// cambie para nada.
//
// POR QUE NO SE VEIA. `renameWorld` renombraba la CARPETA y volvia a escanear,
// pero `scanSavedWorlds` hace esto:
//
//     worldInfo.name = <nombre de la carpeta>;   // el nuevo
//     loadLevelDat(...);                         // y esto lo PISA
//
// y dentro de loadLevelDat, la linea `LevelName=` del archivo sobrescribe el
// nombre con el que quedo guardado -- el VIEJO. La carpeta se renombraba bien
// y la lista seguia mostrando el nombre anterior.
//
// POR QUE NO SE ARREGLA LLAMANDO A saveLevelDat. Esa funcion reescribe el
// archivo entero y de paso RECALCULA: suma la sesion al tiempo jugado y vuelve
// a medir el tamano en disco. Usarla aqui cambiaria datos del mundo por el
// hecho de renombrarlo, que es justo lo que se pidio evitar.
//
// Estos tests fijan la transformacion sobre el CONTENIDO del archivo, que es
// donde estaba el fallo. No tocan disco: se le da el texto de un level.dat
// real y se comprueba que sale.

namespace {

// Replica de lo que hace renombrarEnLevelDat sobre las lineas del archivo.
// Se copia en vez de incluir main.cpp, que arrastraria OpenGL entero; si
// alguien cambia una y no la otra, estos CHECK dejan de describir el juego.
std::vector<std::string> renombrar(const std::vector<std::string>& original,
                                   const std::string& nombreNuevo) {
    std::vector<std::string> out = original;

    bool cambiada = false;
    for (std::string& l : out) {
        if (l.rfind("LevelName=", 0) == 0) {
            l = "LevelName=" + nombreNuevo;
            cambiada = true;
            break;
        }
    }
    if (!cambiada) out.push_back("LevelName=" + nombreNuevo);
    return out;
}

// Un level.dat como los que escribe el juego.
std::vector<std::string> archivoDeEjemplo() {
    return {
        "# VoxelWorld Level Data",
        "# Este archivo contiene metadata completa del mundo",
        "version=1.0",
        "",
        "# Informacion basica",
        "LevelName=Mundo 1",
        "RandomSeed=5792100",
        "",
        "# Timestamps",
        "CreationDate=1789709613",
        "LastPlayed=1790305387",
        "",
        "# Estadisticas",
        "TotalPlaytime=1380.13",
        "WorldSize=4718592",
        "",
        "# Estado",
        "WorldTime=13200.5",
        "GameMode=1",
        "PlayerX=42.5",
        "PlayerY=79.0",
        "PlayerZ=149.5",
    };
}

} // namespace

TEST_CASE("Renombrar: el nombre cambia") {
    const auto antes = archivoDeEjemplo();
    const auto despues = renombrar(antes, "Mi Mundo Nuevo");

    bool encontrado = false;
    for (const std::string& l : despues) {
        if (l.rfind("LevelName=", 0) == 0) {
            CHECK(l == "LevelName=Mi Mundo Nuevo");
            encontrado = true;
        }
    }
    CHECK(encontrado);
}

TEST_CASE("Renombrar: NO cambia NADA mas") {
    // ⭐⭐ LA CONDICION QUE SE PIDIO EXPRESAMENTE.
    //
    // Se compara linea a linea: todas tienen que ser identicas salvo la del
    // nombre. Si alguien sustituyera esto por una reescritura completa del
    // archivo --que es la tentacion obvia, porque ya existe saveLevelDat--
    // este test lo cazaria: esa funcion recalcula el tiempo jugado y el
    // tamano en disco.
    const auto antes = archivoDeEjemplo();
    const auto despues = renombrar(antes, "Otro Nombre");

    REQUIRE(despues.size() == antes.size());

    for (size_t i = 0; i < antes.size(); ++i) {
        if (antes[i].rfind("LevelName=", 0) == 0) continue;   // la unica
        INFO("linea ", i, ": '", antes[i], "' -> '", despues[i], "'");
        CHECK(despues[i] == antes[i]);
    }
}

TEST_CASE("Renombrar: la semilla sobrevive") {
    // La semilla define el mundo entero. Si se perdiera al renombrar, el
    // terreno se regeneraria distinto y el mundo dejaria de ser el mismo.
    const auto despues = renombrar(archivoDeEjemplo(), "Cualquiera");

    bool ok = false;
    for (const std::string& l : despues)
        if (l == "RandomSeed=5792100") ok = true;
    CHECK(ok);
}

TEST_CASE("Renombrar: el tiempo jugado no se toca") {
    // ⭐ EL DATO QUE saveLevelDat SI CAMBIARIA.
    //
    // Esa funcion hace `totalPlaytime + sessionPlaytime`. Renombrar un mundo
    // no es jugarlo, asi que el contador tiene que quedarse donde estaba.
    const auto despues = renombrar(archivoDeEjemplo(), "Cualquiera");

    bool ok = false;
    for (const std::string& l : despues)
        if (l == "TotalPlaytime=1380.13") ok = true;
    CHECK(ok);
}

TEST_CASE("Renombrar: las fechas no se tocan") {
    // Igual que el tiempo jugado: `LastPlayed` dice cuando se jugo por ultima
    // vez, no cuando se renombro.
    const auto despues = renombrar(archivoDeEjemplo(), "Cualquiera");

    bool creacion = false, ultima = false;
    for (const std::string& l : despues) {
        if (l == "CreationDate=1789709613") creacion = true;
        if (l == "LastPlayed=1790305387")   ultima = true;
    }
    CHECK(creacion);
    CHECK(ultima);
}

TEST_CASE("Renombrar: la posicion del jugador se conserva") {
    // Al volver a entrar hay que aparecer donde se dejo el mundo.
    const auto despues = renombrar(archivoDeEjemplo(), "Cualquiera");

    int encontradas = 0;
    for (const std::string& l : despues) {
        if (l == "PlayerX=42.5")  ++encontradas;
        if (l == "PlayerY=79.0")  ++encontradas;
        if (l == "PlayerZ=149.5") ++encontradas;
    }
    CHECK(encontradas == 3);
}

TEST_CASE("Renombrar: un archivo SIN LevelName recibe el campo") {
    // Un mundo antiguo puede no tenerlo. En vez de dejarlo sin nombre, se
    // anade: a partir de ahi el archivo ya lleva el correcto.
    std::vector<std::string> viejo = {
        "version=1.0",
        "RandomSeed=123",
    };

    const auto despues = renombrar(viejo, "Rescatado");

    CHECK(despues.size() == viejo.size() + 1);
    CHECK(despues.back() == "LevelName=Rescatado");

    // Y lo que ya habia sigue intacto.
    CHECK(despues[0] == "version=1.0");
    CHECK(despues[1] == "RandomSeed=123");
}

TEST_CASE("Renombrar: solo se cambia la PRIMERA aparicion") {
    // Un archivo con la clave repetida (corrupto, o editado a mano) no debe
    // acabar con dos nombres distintos. loadLevelDat se queda con el ultimo
    // que lee, asi que dejar dos seria impredecible.
    std::vector<std::string> raro = {
        "LevelName=Uno",
        "RandomSeed=7",
        "LevelName=Dos",
    };

    const auto despues = renombrar(raro, "Nuevo");
    CHECK(despues[0] == "LevelName=Nuevo");
    CHECK(despues[1] == "RandomSeed=7");
    // La segunda se deja tal cual: cambiarla seria tocar mas de lo pedido, y
    // este archivo ya estaba mal antes de renombrar nada.
    CHECK(despues[2] == "LevelName=Dos");
}

TEST_CASE("Renombrar: un nombre con espacios y acentos pasa tal cual") {
    // Los nombres de mundo los valida WorldName antes de llegar aqui; esto
    // solo comprueba que el texto no se estropea por el camino.
    const auto despues = renombrar(archivoDeEjemplo(), "Valle del Ocote");

    bool ok = false;
    for (const std::string& l : despues)
        if (l == "LevelName=Valle del Ocote") ok = true;
    CHECK(ok);
}

// ⭐ RENOMBRAR SIN MOVER LA CARPETA. PEDIDO: "que en cualquier momento, sin
// bugs, el usuario pueda modificar el nombre de su mundo como quiera y cuando
// quiera y que se vea realmente la modificacion". Se vigila el texto del
// motor: son reglas que, si alguien las deshace, devuelven los fallos.
namespace {
std::string motorEntero() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    FuenteMotor::Flujo f{r};
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
std::string cuerpoDe(const std::string& src, const std::string& cabecera, const std::string& hasta) {
    const size_t a = src.find(cabecera);
    if (a == std::string::npos) return {};
    const size_t b = src.find(hasta, a + cabecera.size());
    return src.substr(a, b == std::string::npos ? std::string::npos : b - a);
}
} // namespace

TEST_CASE("Renombrar: no mueve la carpeta, asi que no puede fallar a medias ni con el mundo abierto") {
    const std::string src = motorEntero();
    REQUIRE_FALSE(src.empty());
    const std::string f = cuerpoDe(src, "bool renameWorld(GameState* state, int worldIndex, const std::string& newName) {",
                                   "int indiceDelMundoAbierto");
    REQUIRE_FALSE(f.empty());
    CHECK(f.find("std::filesystem::rename(") == std::string::npos);   // la carpeta se queda
    CHECK(f.find("renombrarEnLevelDat(w.folderPath, titulo)") != std::string::npos);
    CHECK(f.find("w.name = titulo;") != std::string::npos);            // la lista, al instante
    CHECK(f.find("state->currentWorldTitle = titulo;") != std::string::npos);   // y la partida abierta
    CHECK(f.find("w.name = anterior;") != std::string::npos);          // si no se pudo escribir, como estaba
}

TEST_CASE("Renombrar: el mundo se abre y se guarda por su carpeta, no por su nombre") {
    const std::string src = motorEntero();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("state->currentWorldName = carpetaDe(state->savedWorlds[worldIndex]);") != std::string::npos);
    CHECK(src.find("state->currentWorldName = state->savedWorlds[worldIndex].name;") == std::string::npos);
    CHECK(src.find("worldInfo.name == state->currentWorldName") == std::string::npos);
    CHECK(src.find("\"MUNDO\", st->currentWorldName }") == std::string::npos);   // se ve el titulo
}

TEST_CASE("Renombrar: ENTER y GUARDAR van por la misma ruta, tambien desde la pausa, y el fallo se ve") {
    const std::string src = motorEntero();
    REQUIRE_FALSE(src.empty());
    const std::string enPausa = "confirmarNombreEditado(g_gameState, indiceDelMundoAbierto(g_gameState))";
    size_t n = 0;
    for (size_t p = src.find(enPausa); p != std::string::npos; p = src.find(enPausa, p + 1)) ++n;
    CHECK(n == 2);                                                       // ENTER y el boton, en la pausa
    CHECK(src.find("confirmarNombreEditado(g_gameState, g_gameState->selectedWorldIndex);") != std::string::npos);
    CHECK(src.find("confirmarNombreEditado(state, state->selectedWorldIndex);") != std::string::npos);
    const std::string f = cuerpoDe(src, "bool confirmarNombreEditado(GameState* state, int worldIndex) {",
                                   "// Renderizar");
    CHECK(f.find("EL NOMBRE NO PUEDE ESTAR VACIO") != std::string::npos);
    CHECK(f.find("NO SE PUDO GUARDAR EL NOMBRE") != std::string::npos);
    CHECK(src.find("\"CAMBIAR NOMBRE\"") != std::string::npos);
}

TEST_CASE("Renombrar: level.dat se cambia por un temporal, nunca truncando el bueno") {
    const std::string src = motorEntero();
    REQUIRE_FALSE(src.empty());
    const size_t a = src.find("bool renombrarEnLevelDat(const std::string& worldPath,");
    const size_t def = src.rfind("bool renombrarEnLevelDat(const std::string& worldPath,");   // la definicion (la ultima: antes van las declaraciones, en Motor.h)
    REQUIRE(def != std::string::npos);
    CHECK(a < def);   // declarada antes de usarse, definida despues
    const std::string g = src.substr(def, src.find("void saveLevelDat(", def) - def);
    CHECK(g.find("level.dat.nombre") != std::string::npos);
    CHECK(g.find("std::ofstream out(levelPath") == std::string::npos);
}
