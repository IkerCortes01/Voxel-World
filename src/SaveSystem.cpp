#include "SaveSystem.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cstring>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <array>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#endif

namespace fs = std::filesystem;

namespace VoxelWorld {
namespace SaveSystem {

// ============================================================================
// BAJAR LOS DATOS AL DISCO DE VERDAD
// ============================================================================
// `file.flush()` NO guarda nada en el disco: solo vacía el buffer de C++ y le
// entrega los bytes a Windows, que se los queda en su propia caché y los
// escribe cuando le viene bien -- puede tardar decenas de segundos.
//
// Con eso basta si el juego se cierra normal. No basta si se va la luz o el
// PC se congela: entonces Windows pierde lo que tenía en caché y en el disco
// queda un archivo del tamaño correcto lleno de CEROS. El CRC32 lo detecta al
// cargar (eso ya estaba bien hecho), pero el chunk se pierde igual: el
// jugador construye algo, se corta la luz, y su construcción no está.
//
// FlushFileBuffers es la orden que sí obliga al disco a escribir. Es la
// diferencia entre "se lo dije a Windows" y "está grabado".
//
// Cuesta unos milisegundos, así que se llama solo donde importa: al persistir
// las tablas de la región, que son las que dicen dónde vive cada chunk. Si
// esas tablas se corrompen no se pierde un chunk, se pierden los 1024 de la
// región entera.
static void sincronizarConElDisco(const std::string& rutaArchivo) {
#ifdef _WIN32
    // Se abre el MISMO archivo por segunda vez solo para pedir el volcado.
    // std::fstream no deja llegar al handle de Windows que hace falta, y
    // reabrirlo es más simple que sustituir todo el stream por API nativa.
    HANDLE h = CreateFileA(rutaArchivo.c_str(),
                           GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr,
                           OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL,
                           nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(h);
        CloseHandle(h);
    }
#else
    (void)rutaArchivo;
#endif
}

// ============================================================================
// COMPRESSION SYSTEM IMPLEMENTATION
// ============================================================================

// RLE con byte de escape.
// Formato v2: [0xFF][count>=1][value] = run; [0xFF][0x00] = literal 0xFF.
// El formato v1 emitía el literal 0xFF sin escapar, corrompiendo el chunk al
// descomprimir; se conserva un decodificador legacy para leer saves v1.
class SimpleLZ4 {
public:
    static std::vector<uint8_t> compress(const uint8_t* src, size_t srcSize) {
        std::vector<uint8_t> compressed;
        compressed.reserve(srcSize / 2);

        for (size_t i = 0; i < srcSize; ) {
            uint8_t value = src[i];
            size_t runLength = 1;

            while (i + runLength < srcSize && src[i + runLength] == value && runLength < 255) {
                runLength++;
            }

            if (runLength >= 4) {
                // RLE: [0xFF] [count] [value]
                compressed.push_back(0xFF);
                compressed.push_back((uint8_t)runLength);
                compressed.push_back(value);
                i += runLength;
            } else if (value == 0xFF) {
                // Literal 0xFF: debe escaparse para no confundirse con el marcador
                for (size_t j = 0; j < runLength; j++) {
                    compressed.push_back(0xFF);
                    compressed.push_back(0x00);
                }
                i += runLength;
            } else {
                compressed.push_back(value);
                i++;
            }
        }

        return compressed;
    }

    // Devuelve vector vacío si los datos están malformados o exceden dstSize.
    static std::vector<uint8_t> decompress(const uint8_t* src, size_t srcSize, size_t dstSize) {
        std::vector<uint8_t> decompressed;
        decompressed.reserve(dstSize);

        for (size_t i = 0; i < srcSize; ) {
            if (src[i] == 0xFF) {
                if (i + 1 >= srcSize) return {};  // marcador truncado
                uint8_t count = src[i + 1];
                if (count == 0) {
                    // Escape: literal 0xFF
                    if (decompressed.size() + 1 > dstSize) return {};
                    decompressed.push_back(0xFF);
                    i += 2;
                } else {
                    if (i + 2 >= srcSize) return {};  // run truncado
                    uint8_t value = src[i + 2];
                    if (decompressed.size() + count > dstSize) return {};
                    decompressed.insert(decompressed.end(), count, value);
                    i += 3;
                }
            } else {
                if (decompressed.size() + 1 > dstSize) return {};
                decompressed.push_back(src[i]);
                i++;
            }
        }

        return decompressed;
    }

    // Decodificador del formato v1 (sin escape), solo para migrar saves viejos.
    // Acotado a dstSize para que un archivo corrupto no agote la memoria.
    static std::vector<uint8_t> decompressLegacyV1(const uint8_t* src, size_t srcSize, size_t dstSize) {
        std::vector<uint8_t> decompressed;
        decompressed.reserve(dstSize);

        for (size_t i = 0; i < srcSize; ) {
            if (src[i] == 0xFF && i + 2 < srcSize) {
                uint8_t count = src[i + 1];
                uint8_t value = src[i + 2];
                if (decompressed.size() + count > dstSize) return {};
                decompressed.insert(decompressed.end(), count, value);
                i += 3;
            } else {
                if (decompressed.size() + 1 > dstSize) return {};
                decompressed.push_back(src[i]);
                i++;
            }
        }

        return decompressed;
    }
};

// ============================================================================
// ⭐ CODEC v5: PALETA + RUNS POR CAPAS O POR COLUMNAS
// ============================================================================
// PEDIDO: "que regule cuanto espacio tomara VoxelWorld para que no sea para
// nada pesado".
//
// El RLE de arriba trabaja BYTE a BYTE, pero un chunk es un array de
// BlockType, que es un enum: 4 bytes por bloque. La piedra (ID 3) en disco es
// 03 00 00 00 03 00 00 00 ... y ahi no hay ningun run de 4 bytes iguales:
// cada bloque de piedra costaba 4 bytes literales. Solo el aire (00 00 00 00)
// se comprimia. Encima el array va [x][y][z], asi que los runs se cortan cada
// 16 bloques aunque la capa entera sea igual.
//
// Este codec:
//   1. Lee VALORES enteros (4, 2 o 1 bytes, segun lo que divida el tamano),
//      no bytes sueltos.
//   2. Si el tamano es 16 x alto x 16, prueba dos recorridos y se queda el
//      que de menos bytes: POR CAPAS (y, x, z), donde una capa entera de
//      piedra o todo el cielo es UN run, y POR COLUMNAS (x, z, y), donde cada
//      columna es piedra-tierra-pasto-aire en cuatro runs.
//   3. Guarda una PALETA de los valores distintos y cada run como un solo
//      varint: (largo-1) * tamPaleta + indice. Un run corto de un material de
//      la paleta cuesta 1 byte.
//
// MEDIDO (copias de los mundos "Survival" y "Nuevo Mundo", 38 chunks reales,
// releidos y reescritos): chunk medio 80.515 B (v4) -> 6.973 B (v5), 11,5x;
// regions/ de Survival 3.748 KB -> 465 KB. Leer los 38: 1.228 us -> 897 us.
// Escribir: 1.549 us -> 1.777 us (algo mas caro: prueba dos ordenes; solo los chunks modificados).
//
// Formato del flujo (lo cubre el CRC de la cabecera):
//   [codec=1][ancho 1|2|4][orden 0 lineal|1 capas|2 columnas][varint P]
//   [P valores de `ancho` bytes][tokens varint hasta cubrir el chunk]
// codec=0 es el RLE de bytes de siempre, por si algun dato raro (ruido puro)
// sale mas pequeno asi.
class CodecPaleta {
public:
    enum : uint8_t { CODEC_RLE_BYTES = 0, CODEC_PALETA = 1 };
    enum : uint8_t { ORDEN_LINEAL = 0, ORDEN_CAPAS = 1, ORDEN_COLUMNAS = 2 };

    static void ponerVarint(std::vector<uint8_t>& o, uint64_t v) {
        while (v >= 0x80) { o.push_back((uint8_t)(v | 0x80)); v >>= 7; }
        o.push_back((uint8_t)v);
    }
    static bool leerVarint(const uint8_t* s, size_t n, size_t& i, uint64_t& v) {
        v = 0;
        for (int sh = 0; sh < 64; sh += 7) {
            if (i >= n) return false;
            const uint8_t b = s[i++];
            v |= (uint64_t)(b & 0x7F) << sh;
            if (!(b & 0x80)) return true;
        }
        return false;   // varint de mas de 10 bytes: corrupto
    }

    static uint32_t leerValor(const uint8_t* p, uint8_t ancho) {
        uint32_t v = 0;
        memcpy(&v, p, ancho);   // little-endian en x86/x64
        return v;
    }

    // Los valores del array [x][y][z] (16 x alto x 16) en el orden del
    // recorrido. Copiar primero a un array contiguo y despues buscar runs es
    // mucho mas rapido que calcular la posicion de cada valor al vuelo.
    // A = ancho en bytes, como constante: asi cada copia es un solo mov y no
    // una llamada a memcpy por bloque (MEDIDO: leer un chunk bajaba solo de
    // 1,9 a 1,8 ms con el ancho variable; ver el informe).
    template <int A>
    static void aSecuenciaT(const uint8_t* src, uint8_t orden, size_t alto, size_t cuenta, uint32_t* seq) {
        size_t k = 0;
        auto leer = [&](size_t i) { uint32_t v = 0; memcpy(&v, src + i * A, A); return v; };
        if (orden == ORDEN_CAPAS) {
            for (size_t y = 0; y < alto; ++y)
                for (size_t x = 0; x < 16; ++x) {
                    const size_t base = (x * alto + y) << 4;
                    for (size_t z = 0; z < 16; ++z) seq[k++] = leer(base + z);
                }
        } else if (orden == ORDEN_COLUMNAS) {
            for (size_t x = 0; x < 16; ++x)
                for (size_t z = 0; z < 16; ++z)
                    for (size_t y = 0; y < alto; ++y) seq[k++] = leer(((x * alto + y) << 4) + z);
        } else {
            for (; k < cuenta; ++k) seq[k] = leer(k);
        }
    }
    template <int A>
    static void deSecuenciaT(const uint32_t* seq, size_t cuenta, uint8_t orden, size_t alto, uint8_t* dst) {
        size_t k = 0;
        auto poner = [&](size_t i, uint32_t v) { memcpy(dst + i * A, &v, A); };
        if (orden == ORDEN_CAPAS) {
            for (size_t y = 0; y < alto; ++y)
                for (size_t x = 0; x < 16; ++x) {
                    const size_t base = (x * alto + y) << 4;
                    for (size_t z = 0; z < 16; ++z) poner(base + z, seq[k++]);
                }
        } else if (orden == ORDEN_COLUMNAS) {
            for (size_t x = 0; x < 16; ++x)
                for (size_t z = 0; z < 16; ++z)
                    for (size_t y = 0; y < alto; ++y) poner(((x * alto + y) << 4) + z, seq[k++]);
        } else {
            for (; k < cuenta; ++k) poner(k, seq[k]);
        }
    }
    // Los valores del array [x][y][z] (16 x alto x 16) en el orden del
    // recorrido. Copiar primero a un array contiguo y despues buscar runs es
    // mucho mas rapido que calcular la posicion de cada valor al vuelo.
    static void aSecuencia(const uint8_t* src, uint8_t ancho, uint8_t orden, size_t alto,
                           size_t cuenta, std::vector<uint32_t>& seq) {
        seq.resize(cuenta);
        if (cuenta == 0) return;
        if (ancho == 4)      aSecuenciaT<4>(src, orden, alto, cuenta, seq.data());
        else if (ancho == 2) aSecuenciaT<2>(src, orden, alto, cuenta, seq.data());
        else                 aSecuenciaT<1>(src, orden, alto, cuenta, seq.data());
    }
    static void deSecuencia(const std::vector<uint32_t>& seq, uint8_t ancho, uint8_t orden,
                            size_t alto, uint8_t* dst) {
        if (seq.empty()) return;
        if (ancho == 4)      deSecuenciaT<4>(seq.data(), seq.size(), orden, alto, dst);
        else if (ancho == 2) deSecuenciaT<2>(seq.data(), seq.size(), orden, alto, dst);
        else                 deSecuenciaT<1>(seq.data(), seq.size(), orden, alto, dst);
    }

    static std::vector<uint8_t> codificar(const std::vector<uint32_t>& seq, uint8_t ancho, uint8_t orden) {
        // Paleta: busqueda lineal con el ultimo acierto primero. Un chunk
        // tiene decenas de materiales y solo se consulta una vez por RUN, no
        // por bloque, asi que es mas rapido que un hash.
        std::vector<uint32_t> paleta;
        std::vector<std::pair<uint32_t, uint32_t>> runs;   // (indice, largo)
        runs.reserve(2048);
        uint32_t ultimoIdx = 0;
        const size_t cuenta = seq.size();
        size_t k = 0;
        while (k < cuenta) {
            const uint32_t v = seq[k];
            size_t fin = k + 1;
            while (fin < cuenta && seq[fin] == v) ++fin;
            uint32_t idx = ultimoIdx;
            if (idx >= paleta.size() || paleta[idx] != v) {
                idx = (uint32_t)(std::find(paleta.begin(), paleta.end(), v) - paleta.begin());
                if (idx == paleta.size()) paleta.push_back(v);
                ultimoIdx = idx;
            }
            runs.push_back({idx, (uint32_t)(fin - k)});
            k = fin;
        }

        std::vector<uint8_t> out;
        out.reserve(16 + paleta.size() * ancho + runs.size() * 2);
        out.push_back(CODEC_PALETA);
        out.push_back(ancho);
        out.push_back(orden);
        ponerVarint(out, paleta.size());
        for (uint32_t v : paleta) {
            const uint8_t* b = (const uint8_t*)&v;
            out.insert(out.end(), b, b + ancho);
        }
        const uint64_t P = paleta.size();
        for (const auto& r : runs) ponerVarint(out, (uint64_t)(r.second - 1) * P + r.first);
        return out;
    }

    static std::vector<uint8_t> comprimir(const uint8_t* src, size_t n) {
        const uint8_t ancho = (n % 4 == 0) ? 4 : (n % 2 == 0) ? 2 : 1;
        const size_t cuenta = n / ancho;
        const size_t alto = cuenta / 256;
        std::vector<uint32_t> seq;
        if (cuenta == 0 || cuenta % 256 != 0) {
            aSecuencia(src, ancho, ORDEN_LINEAL, 0, cuenta, seq);
            return codificar(seq, ancho, ORDEN_LINEAL);
        }
        aSecuencia(src, ancho, ORDEN_CAPAS, alto, cuenta, seq);
        std::vector<uint8_t> mejor = codificar(seq, ancho, ORDEN_CAPAS);
        aSecuencia(src, ancho, ORDEN_COLUMNAS, alto, cuenta, seq);
        std::vector<uint8_t> otra = codificar(seq, ancho, ORDEN_COLUMNAS);
        return (otra.size() < mejor.size()) ? otra : mejor;
    }

    // Devuelve vacio si el flujo esta malformado (y dstSize > 0).
    static std::vector<uint8_t> descomprimir(const uint8_t* src, size_t sn, size_t dstSize) {
        if (sn < 1) return {};
        if (src[0] == CODEC_RLE_BYTES) {
            return SimpleLZ4::decompress(src + 1, sn - 1, dstSize);
        }
        if (src[0] != CODEC_PALETA || sn < 4) return {};
        const uint8_t ancho = src[1], orden = src[2];
        if (ancho != 1 && ancho != 2 && ancho != 4) return {};
        if (dstSize % ancho != 0 || orden > ORDEN_COLUMNAS) return {};
        const size_t cuenta = dstSize / ancho;
        if (orden != ORDEN_LINEAL && (cuenta == 0 || cuenta % 256 != 0)) return {};
        const size_t alto = cuenta / 256;

        size_t i = 3;
        uint64_t P = 0;
        if (!leerVarint(src, sn, i, P)) return {};
        if (P > cuenta || (P == 0 && cuenta > 0)) return {};
        if (P * ancho > sn - i) return {};
        std::vector<uint32_t> paleta((size_t)P);
        for (auto& v : paleta) { v = leerValor(src + i, ancho); i += ancho; }

        std::vector<uint32_t> seq(cuenta);
        size_t k = 0;
        while (k < cuenta) {
            uint64_t t = 0;
            if (!leerVarint(src, sn, i, t)) return {};
            const uint64_t largo = t / P + 1;
            if (largo > cuenta - k) return {};
            std::fill_n(seq.begin() + (ptrdiff_t)k, (size_t)largo, paleta[(size_t)(t % P)]);
            k += (size_t)largo;
        }
        if (i != sn) return {};   // basura al final: no es un flujo nuestro
        std::vector<uint8_t> out(dstSize);
        deSecuencia(seq, ancho, orden, alto, out.data());
        return out;
    }
};

CompressionSystem::CompressionSystem(Algorithm algo, int level)
    : algorithm(algo), compressionLevel(level) {}

std::vector<uint8_t> CompressionSystem::compress(const uint8_t* data, size_t size) {
    switch (algorithm) {
        case Algorithm::LZ4:
            return SimpleLZ4::compress(data, size);
        case Algorithm::NONE:
        default:
            return std::vector<uint8_t>(data, data + size);
    }
}

std::vector<uint8_t> CompressionSystem::decompress(const uint8_t* data, size_t compressedSize, size_t uncompressedSize) {
    switch (algorithm) {
        case Algorithm::LZ4:
            return SimpleLZ4::decompress(data, compressedSize, uncompressedSize);
        case Algorithm::NONE:
        default:
            return std::vector<uint8_t>(data, data + compressedSize);
    }
}

// CRC32 estándar (polinomio 0xEDB88320, tabla generada una sola vez)
uint32_t CompressionSystem::calculateCRC32(const uint8_t* data, size_t size) {
    static const std::array<uint32_t, 256> table = []() {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) {
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

// Réplica exacta del "CRC" defectuoso de la versión 1 (tabla vacía, algoritmo
// degenerado). Solo se usa para verificar saves v1 existentes.
static uint32_t legacyCRC32v1(const uint8_t* data, size_t size) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < size; i++) {
        uint8_t byte = data[i];
        crc = (crc >> 8) ^ ((crc ^ byte) & 0xFF);
    }
    return ~crc;
}

// ============================================================================
// SAVE JOURNAL IMPLEMENTATION
// ============================================================================

SaveJournal::SaveJournal(const std::string& worldPath)
    : journalPath(worldPath + "/save.journal") {
    fs::create_directories(worldPath);
}

SaveJournal::~SaveJournal() {
    if (journalFile.is_open()) {
        journalFile.close();
    }
}

void SaveJournal::beginTransaction(const std::string& operation) {
    std::lock_guard<std::mutex> lock(journalMutex);

    if (!journalFile.is_open()) {
        journalFile.open(journalPath, std::ios::app);
    }

    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);

    journalFile << "BEGIN " << timestamp << " " << operation << std::endl;
    journalFile.flush();
}

void SaveJournal::endTransaction() {
    std::lock_guard<std::mutex> lock(journalMutex);

    if (journalFile.is_open()) {
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::system_clock::to_time_t(now);
        journalFile << "END " << timestamp << std::endl;
        journalFile.flush();
    }
}

void SaveJournal::rollback() {
    std::lock_guard<std::mutex> lock(journalMutex);
    // Close and delete journal
    if (journalFile.is_open()) {
        journalFile.close();
    }
    fs::remove(journalPath);
}

bool SaveJournal::hasUnfinishedTransactions() {
    std::lock_guard<std::mutex> lock(journalMutex);
    std::ifstream check(journalPath);
    if (!check.is_open()) return false;

    std::string line;
    int begins = 0, ends = 0;
    while (std::getline(check, line)) {
        if (line.find("BEGIN") == 0) begins++;
        if (line.find("END") == 0) ends++;
    }

    return begins > ends;
}

void SaveJournal::recover() {
    if (hasUnfinishedTransactions()) {
        std::cout << "[SaveJournal] Recovering from incomplete transaction..." << std::endl;
        rollback();
    }
}

// ============================================================================
// REGION FILE IMPLEMENTATION
// ============================================================================

RegionFile::RegionFile(const std::string& path, const std::string& worldName, uint64_t seed)
    : filePath(path), isDirty(false) {

    // Initialize header
    memset(&header, 0, sizeof(RegionHeader));
    memcpy(header.magic, "VXRF", 4);
    header.version = SAVE_VERSION;
    header.timestamp = (uint32_t)time(nullptr);
    header.chunkCount = 0;
    header.flags = 0;
    strncpy(header.worldName, worldName.c_str(), sizeof(header.worldName) - 1);
    header.worldSeed = seed;

    // Initialize offset/size tables
    chunkOffsets.resize(1024, 0);
    chunkSizes.resize(1024, 0);
}

RegionFile::~RegionFile() {
    close();
}

bool RegionFile::open() {
    std::lock_guard<std::mutex> lock(fileMutex);

    // Create directory if needed
    fs::path filepath(filePath);
    fs::create_directories(filepath.parent_path());

    // Open or create file
    if (fs::exists(filePath)) {
        file.open(filePath, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) return false;

        // Read header
        file.read((char*)&header, sizeof(RegionHeader));
        if (!file.good()) {
            std::cerr << "[RegionFile] Header truncado en " << filePath << std::endl;
            return false;
        }

        // Verify magic
        if (memcmp(header.magic, "VXRF", 4) != 0) {
            std::cerr << "[RegionFile] Invalid magic number in " << filePath << std::endl;
            return false;
        }

        if (header.version == 0 || header.version > (uint32_t)SAVE_VERSION) {
            std::cerr << "[RegionFile] Version no soportada (" << header.version
                      << ") en " << filePath << std::endl;
            return false;
        }

        // Read offset table
        for (int i = 0; i < 1024; i++) {
            file.read((char*)&chunkOffsets[i], sizeof(uint32_t));
        }

        // Read size table
        for (int i = 0; i < 1024; i++) {
            file.read((char*)&chunkSizes[i], sizeof(uint32_t));
        }

        if (!file.good()) {
            std::cerr << "[RegionFile] Tablas truncadas en " << filePath << std::endl;
            return false;
        }

        // Lo que la tabla no usa (chunks reescritos en sesiones anteriores)
        // queda libre para los proximos guardados.
        calcularHuecos();

    } else {
        // Create new file
        file.open(filePath, std::ios::in | std::ios::out | std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;

        // Write header
        file.write((char*)&header, sizeof(RegionHeader));

        // Write empty offset table
        for (int i = 0; i < 1024; i++) {
            uint32_t zero = 0;
            file.write((char*)&zero, sizeof(uint32_t));
        }

        // Write empty size table
        for (int i = 0; i < 1024; i++) {
            uint32_t zero = 0;
            file.write((char*)&zero, sizeof(uint32_t));
        }

        file.flush();
        finArchivo = (uint32_t)(sizeof(RegionHeader) + 2 * 1024 * sizeof(uint32_t));
    }

    return true;
}

static uint32_t alinearAlGranulo(uint32_t n) {
    return (n + (uint32_t)GRANULO_REGION - 1) & ~((uint32_t)GRANULO_REGION - 1);
}

// Fin del ultimo byte al que apunta la tabla (o el inicio de los datos si la
// region esta vacia). Requiere fileMutex.
uint32_t RegionFile::finUsado() const {
    uint32_t fin = (uint32_t)(sizeof(RegionHeader) + 2 * 1024 * sizeof(uint32_t));
    for (int i = 0; i < 1024; i++) {
        if (chunkOffsets[i] == 0 || chunkSizes[i] == 0 || chunkSizes[i] > (uint32_t)MAX_CHUNK_SIZE) continue;
        fin = (std::max)(fin, chunkOffsets[i] + alinearAlGranulo(chunkSizes[i]));
    }
    return fin;
}

// ⭐ Reconstruye los huecos a partir de la tabla, que es la verdad del disco:
// todo lo que ningun chunk usa se puede reescribir. Requiere fileMutex.
void RegionFile::calcularHuecos() {
    const uint32_t inicioDatos = (uint32_t)(sizeof(RegionHeader) + 2 * 1024 * sizeof(uint32_t));
    std::vector<std::pair<uint32_t, uint32_t>> usados;
    for (int i = 0; i < 1024; i++) {
        if (chunkOffsets[i] < inicioDatos || chunkSizes[i] == 0 ||
            chunkSizes[i] > (uint32_t)MAX_CHUNK_SIZE) continue;
        usados.push_back({chunkOffsets[i], chunkOffsets[i] + alinearAlGranulo(chunkSizes[i])});
    }
    std::sort(usados.begin(), usados.end());

    file.clear();
    file.seekg(0, std::ios::end);
    const uint32_t tam = (uint32_t)file.tellg();
    file.clear();

    huecosLibres.clear();
    huecosPendientes.clear();
    uint32_t cursor = inicioDatos;
    for (const auto& u : usados) {
        if (u.first > cursor) huecosLibres.push_back({cursor, u.first});
        cursor = (std::max)(cursor, u.second);
    }
    if (tam > cursor) huecosLibres.push_back({cursor, tam});
    finArchivo = (std::max)(cursor, tam);
}

void RegionFile::close() {
    std::lock_guard<std::mutex> lock(fileMutex);
    if (file.is_open()) {
        // Cerrar el mundo es el punto donde todo tiene que estar grabado de
        // verdad: se espera al disco.
        flushLocked(true);
        file.close();

        // ⭐ Y SE RECORTA LA COLA QUE YA NO SE USA. Es seguro: la tabla que
        // acaba de bajar al disco no apunta mas alla de finUsado().
        std::error_code ec;
        const uint32_t fin = finUsado();
        const auto tam = fs::file_size(filePath, ec);
        if (!ec && tam > fin) fs::resize_file(filePath, fin, ec);
    }
}

bool RegionFile::saveChunk(int localX, int localZ, const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(fileMutex);

    if (!file.is_open()) return false;

    int index = getChunkIndex(localX, localZ);
    uint32_t dataSize = (uint32_t)data.size();

    if (dataSize == 0 || dataSize > (uint32_t)MAX_CHUNK_SIZE) {
        std::cerr << "[RegionFile] saveChunk rechazado: tamano invalido " << dataSize << std::endl;
        return false;
    }

    // ⭐ DONDE VA: EL PRIMER HUECO LIBRE QUE QUEPA, O AL FINAL.
    //
    // Antes iba SIEMPRE al final y el sitio viejo del chunk quedaba muerto:
    // cada vez que el jugador volvia a tocar un chunk ya guardado, la region
    // crecia otros 4 KB+ y no encogia nunca. Ahora el sitio viejo pasa a
    // huecosPendientes y, tras el siguiente volcado al disco, se reutiliza.
    //
    // La garantia frente a cortes de luz se mantiene: NUNCA se escribe
    // encima de datos a los que apunte la tabla del disco. Un hueco solo es
    // libre cuando la tabla que ya no lo usa esta grabada de verdad.
    const uint32_t necesario = alinearAlGranulo(dataSize);
    size_t hueco = huecosLibres.size();
    for (size_t h = 0; h < huecosLibres.size(); ++h) {
        if (huecosLibres[h].second - huecosLibres[h].first >= necesario) { hueco = h; break; }
    }
    const bool alFinal = (hueco == huecosLibres.size());
    const uint32_t offset = alFinal ? finArchivo : huecosLibres[hueco].first;

    file.clear();
    file.seekp(offset);
    file.write((const char*)data.data(), dataSize);

    // Al final se rellena hasta el granulo, para que el archivo acabe donde
    // dice finArchivo. Dentro de un hueco no hace falta.
    if (alFinal && necesario > dataSize) {
        static const uint8_t ceros[GRANULO_REGION] = {};
        file.write((const char*)ceros, necesario - dataSize);
    }

    if (!file.good()) {
        // Escritura fallida: NO actualizar tablas — la entrada anterior (si
        // existía) sigue apuntando a datos completos y válidos.
        std::cerr << "[RegionFile] Error de escritura en " << filePath << std::endl;
        file.clear();
        return false;
    }

    if (alFinal) {
        finArchivo = offset + necesario;
    } else {
        huecosLibres[hueco].first += necesario;
        if (huecosLibres[hueco].first >= huecosLibres[hueco].second)
            huecosLibres.erase(huecosLibres.begin() + (ptrdiff_t)hueco);
    }

    // Update tables (los datos ya están completos en disco: si crasheamos
    // antes del flush, la tabla vieja sigue apuntando al chunk anterior íntegro)
    bool wasNew = (chunkOffsets[index] == 0);
    if (!wasNew && chunkSizes[index] > 0 && chunkSizes[index] <= (uint32_t)MAX_CHUNK_SIZE &&
        chunkOffsets[index] >= (uint32_t)(sizeof(RegionHeader) + 2 * 1024 * sizeof(uint32_t))) {
        huecosPendientes.push_back({chunkOffsets[index],
                                    chunkOffsets[index] + alinearAlGranulo(chunkSizes[index])});
    }
    chunkOffsets[index] = offset;
    chunkSizes[index] = dataSize;
    sinVolcarAlDisco = true;

    // Solo contar chunks nuevos, no sobreescrituras
    if (wasNew) {
        header.chunkCount++;
    }
    header.timestamp = (uint32_t)time(nullptr);

    isDirty = true;

    // ⭐ Persistir tablas inmediatamente: reduce la ventana en la que un crash
    // deja datos escritos pero no referenciados por la tabla.
    //
    // SIN volcado al disco: aquí se guardan chunks de uno en uno y en tandas
    // (al alejarse el jugador se descargan varios de golpe), así que forzar el
    // disco en cada uno serían decenas de esperas de milisegundos seguidas.
    // No hace falta: los datos del chunk se escribieron ANTES que la tabla, y
    // si Windows solo alcanza a grabar parte de esto, la tabla vieja sigue
    // apuntando al guardado anterior íntegro. El volcado duro se hace al
    // cerrar la región (close) y en el guardado explícito (flush).
    flushLocked(false);
    return true;
}

std::vector<uint8_t> RegionFile::loadChunk(int localX, int localZ) {
    std::lock_guard<std::mutex> lock(fileMutex);

    if (!file.is_open()) return {};

    int index = getChunkIndex(localX, localZ);
    uint32_t offset = chunkOffsets[index];
    uint32_t size = chunkSizes[index];

    if (offset == 0 || size == 0) return {};

    // ⭐ Validar contra valores corruptos del archivo: sin esto, un size
    // arbitrario provoca una allocación no acotada (hasta 4 GiB)
    if (size > (uint32_t)MAX_CHUNK_SIZE) {
        std::cerr << "[RegionFile] Chunk (" << localX << "," << localZ
                  << ") con tamano corrupto: " << size << std::endl;
        return {};
    }
    constexpr uint32_t dataStart = sizeof(RegionHeader) + 2 * 1024 * sizeof(uint32_t);
    if (offset < dataStart) {
        std::cerr << "[RegionFile] Chunk (" << localX << "," << localZ
                  << ") con offset corrupto: " << offset << std::endl;
        return {};
    }

    // Read chunk data
    std::vector<uint8_t> data(size);
    file.seekg(offset);
    file.read((char*)data.data(), size);

    if (!file.good() || (size_t)file.gcount() != size) {
        std::cerr << "[RegionFile] Lectura truncada del chunk (" << localX
                  << "," << localZ << ")" << std::endl;
        file.clear();
        return {};
    }

    return data;
}

bool RegionFile::hasChunk(int localX, int localZ) const {
    std::lock_guard<std::mutex> lock(fileMutex);
    int index = getChunkIndex(localX, localZ);
    return chunkOffsets[index] != 0;
}

void RegionFile::flush() {
    std::lock_guard<std::mutex> lock(fileMutex);
    // Guardado explícito (autoguardado, salir al menú): aquí sí se espera al
    // disco, es el momento en que el jugador da por hecho que está guardado.
    flushLocked(true);
}

void RegionFile::flushLocked(bool bajarAlDisco) {
    // ⭐ CORREGIDO: antes era `if (!isDirty) return;` y saveChunk llama a
    // flushLocked(false), que deja isDirty en false. Resultado: el
    // flushLocked(true) de close()/flush() se salia sin llamar NUNCA a
    // FlushFileBuffers. Ahora se recuerda aparte lo que falta bajar al disco.
    if (!isDirty) {
        if (bajarAlDisco && sinVolcarAlDisco) {
            sincronizarConElDisco(filePath);
            sinVolcarAlDisco = false;
            liberarHuecosPendientes();
        }
        return;
    }

    // Write header
    file.seekp(0);
    file.write((char*)&header, sizeof(RegionHeader));

    // Write offset table
    for (int i = 0; i < 1024; i++) {
        file.write((char*)&chunkOffsets[i], sizeof(uint32_t));
    }

    // Write size table
    for (int i = 0; i < 1024; i++) {
        file.write((char*)&chunkSizes[i], sizeof(uint32_t));
    }

    file.flush();

    // ⭐ Y AHORA SÍ, AL DISCO.
    //
    // Hasta esta línea los bytes solo han llegado a la caché de Windows. El
    // orden importa y es el que hay: primero se escriben los DATOS del chunk
    // (saveChunk, más arriba) y solo después las TABLAS que apuntan a ellos.
    // Así, si el corte ocurre en medio, la tabla vieja sigue señalando datos
    // completos del guardado anterior y no se pierde nada.
    //
    // Sin este volcado ese orden no valía de nada: Windows puede escribir la
    // tabla nueva ANTES que los datos a los que apunta, y entonces la tabla
    // dice "el chunk está en el byte 40960" donde solo hay ceros.
    if (bajarAlDisco) {
        sincronizarConElDisco(filePath);
        sinVolcarAlDisco = false;
        // La tabla del disco ya no apunta a los sitios viejos: son libres.
        liberarHuecosPendientes();
    }

    isDirty = false;
}

// Pasa los huecos pendientes a libres y junta los contiguos. Solo se llama
// justo despues de un volcado al disco. Requiere fileMutex.
void RegionFile::liberarHuecosPendientes() {
    if (huecosPendientes.empty()) return;
    huecosLibres.insert(huecosLibres.end(), huecosPendientes.begin(), huecosPendientes.end());
    huecosPendientes.clear();
    std::sort(huecosLibres.begin(), huecosLibres.end());
    std::vector<std::pair<uint32_t, uint32_t>> juntos;
    for (const auto& h : huecosLibres) {
        if (!juntos.empty() && h.first <= juntos.back().second)
            juntos.back().second = (std::max)(juntos.back().second, h.second);
        else
            juntos.push_back(h);
    }
    huecosLibres.swap(juntos);
}

// ============================================================================
// CHUNK SERIALIZER IMPLEMENTATION
// ============================================================================

ChunkSerializer::ChunkSerializer() : compression(CompressionSystem::Algorithm::LZ4, 3) {}

std::vector<uint8_t> ChunkSerializer::serialize(
    int chunkX, int chunkZ,
    const void* blockData, size_t blockDataSize,
    const ChunkMetadata& metadata,
    bool /*useDeltaCompression*/)   // reservado en la firma; sin implementar
{
    std::vector<uint8_t> result;

    // ⭐ v5: paleta + runs por capas (ver CodecPaleta). Si el resultado no
    // baja de la mitad del original (datos sin estructura), se prueba
    // tambien el RLE de bytes y se queda el menor.
    const uint8_t* src = (const uint8_t*)blockData;
    std::vector<uint8_t> compressed = CodecPaleta::comprimir(src, blockDataSize);
    if (compressed.size() > blockDataSize / 2) {
        std::vector<uint8_t> rle = SimpleLZ4::compress(src, blockDataSize);
        if (rle.size() + 1 < compressed.size()) {
            compressed.clear();
            compressed.push_back(CodecPaleta::CODEC_RLE_BYTES);
            compressed.insert(compressed.end(), rle.begin(), rle.end());
        }
    }

    // Build header
    ChunkSaveHeader header;
    memset(&header, 0, sizeof(ChunkSaveHeader));
    memcpy(header.magic, "CHNK", 4);
    header.version = SAVE_VERSION;
    header.compressedSize = (uint32_t)compressed.size();
    header.uncompressedSize = (uint32_t)blockDataSize;
    header.crc32 = CompressionSystem::calculateCRC32(compressed.data(), compressed.size());
    header.flags = 0x01; // Compressed flag
    header.chunkX = chunkX;
    header.chunkZ = chunkZ;
    header.timestamp = metadata.lastModified;
    header.blockCount = metadata.blockChanges;

    // Write header
    result.resize(sizeof(ChunkSaveHeader));
    memcpy(result.data(), &header, sizeof(ChunkSaveHeader));

    // Append compressed data
    result.insert(result.end(), compressed.begin(), compressed.end());

    return result;
}

bool ChunkSerializer::deserialize(
    const std::vector<uint8_t>& data,
    void* blockDataOut, size_t blockDataSize,
    ChunkMetadata& metadataOut)
{
    if (data.size() < sizeof(ChunkSaveHeader)) return false;

    // Read header
    ChunkSaveHeader header;
    memcpy(&header, data.data(), sizeof(ChunkSaveHeader));

    // Verify magic
    if (memcmp(header.magic, "CHNK", 4) != 0) return false;

    // ⭐ Validar campos del header ANTES de usarlos como longitudes:
    // un archivo corrupto/truncado no debe provocar lecturas fuera del buffer
    // ni allocaciones gigantes.
    if (header.version == 0 || header.version > (uint32_t)SAVE_VERSION) {
        std::cerr << "[ChunkSerializer] Version no soportada: " << header.version << std::endl;
        return false;
    }
    if (header.compressedSize == 0 ||
        header.compressedSize > (uint32_t)MAX_CHUNK_SIZE ||
        data.size() < sizeof(ChunkSaveHeader) + header.compressedSize) {
        std::cerr << "[ChunkSerializer] compressedSize invalido: " << header.compressedSize
                  << " (buffer: " << data.size() << ")" << std::endl;
        return false;
    }
    if (header.uncompressedSize != blockDataSize) {
        std::cerr << "[ChunkSerializer] uncompressedSize no coincide: "
                  << header.uncompressedSize << " vs " << blockDataSize << std::endl;
        return false;
    }

    const uint8_t* compressedData = data.data() + sizeof(ChunkSaveHeader);

    // Verify CRC (algoritmo según versión del archivo)
    uint32_t calculatedCRC = (header.version >= 2)
        ? CompressionSystem::calculateCRC32(compressedData, header.compressedSize)
        : legacyCRC32v1(compressedData, header.compressedSize);
    if (calculatedCRC != header.crc32) {
        std::cerr << "[ChunkSerializer] CRC mismatch!" << std::endl;
        return false;
    }

    // Decompress (decodificador según versión del archivo)
    // v5+: CodecPaleta (primer byte = codec). v2-v4: RLE de bytes. v1: RLE
    // sin escape. Los mundos viejos se siguen leyendo; al volver a guardar un
    // chunk se escribe ya en v5.
    std::vector<uint8_t> decompressed =
        (header.version >= (uint32_t)SAVE_VERSION_CODEC_PALETA)
            ? CodecPaleta::descomprimir(compressedData, header.compressedSize, header.uncompressedSize)
        : (header.version >= 2)
            ? SimpleLZ4::decompress(compressedData, header.compressedSize, header.uncompressedSize)
            : SimpleLZ4::decompressLegacyV1(compressedData, header.compressedSize, header.uncompressedSize);

    if (decompressed.size() != blockDataSize) {
        std::cerr << "[ChunkSerializer] Size mismatch!" << std::endl;
        return false;
    }

    // Copy to output
    memcpy(blockDataOut, decompressed.data(), blockDataSize);

    // Fill metadata
    metadataOut.lastModified = header.timestamp;
    metadataOut.blockChanges = header.blockCount;

    return true;
}

bool ChunkSerializer::validate(const std::vector<uint8_t>& data) {
    if (data.size() < sizeof(ChunkSaveHeader)) return false;

    ChunkSaveHeader header;
    memcpy(&header, data.data(), sizeof(ChunkSaveHeader));

    if (memcmp(header.magic, "CHNK", 4) != 0) return false;

    // Mismas validaciones de límites que deserialize
    if (header.version == 0 || header.version > (uint32_t)SAVE_VERSION) return false;
    if (header.compressedSize == 0 ||
        header.compressedSize > (uint32_t)MAX_CHUNK_SIZE ||
        data.size() < sizeof(ChunkSaveHeader) + header.compressedSize) {
        return false;
    }

    const uint8_t* compressedData = data.data() + sizeof(ChunkSaveHeader);
    uint32_t calculatedCRC = (header.version >= 2)
        ? CompressionSystem::calculateCRC32(compressedData, header.compressedSize)
        : legacyCRC32v1(compressedData, header.compressedSize);

    return calculatedCRC == header.crc32;
}

// ============================================================================
// SAVE QUEUE IMPLEMENTATION
// ============================================================================

void SaveQueue::push(SaveTask&& task) {
    std::lock_guard<std::mutex> lock(queueMutex);
    tasks.push(std::move(task));
    queueSize.fetch_add(1);
    queueCV.notify_one();
}

bool SaveQueue::pop(SaveTask& taskOut, int timeoutMs) {
    std::unique_lock<std::mutex> lock(queueMutex);

    if (tasks.empty()) {
        if (timeoutMs > 0) {
            queueCV.wait_for(lock, std::chrono::milliseconds(timeoutMs));
        }
    }

    if (tasks.empty()) return false;

    taskOut = std::move(tasks.front());
    tasks.pop();
    queueSize.fetch_sub(1);
    return true;
}

void SaveQueue::clear() {
    std::lock_guard<std::mutex> lock(queueMutex);
    while (!tasks.empty()) {
        tasks.pop();
    }
    queueSize.store(0);
}

// ============================================================================
// BACKUP MANAGER IMPLEMENTATION
// ============================================================================

BackupManager::BackupManager(const std::string& path, int maxBackups)
    : worldPath(path), maxBackups(maxBackups) {}

void BackupManager::createBackup(const std::string& backupName) {
    std::lock_guard<std::mutex> lock(backupMutex);

    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);

    std::stringstream ss;
    ss << "backup_" << timestamp;
    std::string name = backupName.empty() ? ss.str() : backupName;

    fs::path backupPath = fs::path(worldPath) / "backups" / name;
    fs::create_directories(backupPath);

    try {
        // ⭐ Copiar hijo por hijo EXCLUYENDO backups/: copiar worldPath entero
        // metía los backups anteriores dentro del nuevo (crecimiento exponencial)
        for (const auto& entry : fs::directory_iterator(worldPath)) {
            if (entry.path().filename() == "backups") continue;
            fs::copy(entry.path(), backupPath / entry.path().filename(),
                     fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        }
        std::cout << "[BackupManager] Created backup: " << name << std::endl;
    } catch (const fs::filesystem_error& e) {
        std::cerr << "[BackupManager] Backup failed: " << e.what() << std::endl;
    }

    cleanOldBackups();
}

void BackupManager::cleanOldBackups() {
    fs::path backupsDir = fs::path(worldPath) / "backups";
    if (!fs::exists(backupsDir)) return;

    std::vector<fs::path> backups;
    for (const auto& entry : fs::directory_iterator(backupsDir)) {
        if (entry.is_directory()) {
            backups.push_back(entry.path());
        }
    }

    if (backups.size() <= (size_t)maxBackups) return;

    // Sort by modification time
    std::sort(backups.begin(), backups.end(), [](const fs::path& a, const fs::path& b) {
        return fs::last_write_time(a) < fs::last_write_time(b);
    });

    // Delete oldest
    size_t toDelete = backups.size() - maxBackups;
    for (size_t i = 0; i < toDelete; i++) {
        fs::remove_all(backups[i]);
        std::cout << "[BackupManager] Deleted old backup: " << backups[i].filename() << std::endl;
    }
}

std::vector<std::string> BackupManager::listBackups() {
    std::vector<std::string> result;
    fs::path backupsDir = fs::path(worldPath) / "backups";

    if (!fs::exists(backupsDir)) return result;

    for (const auto& entry : fs::directory_iterator(backupsDir)) {
        if (entry.is_directory()) {
            result.push_back(entry.path().filename().string());
        }
    }

    return result;
}

void BackupManager::restoreBackup(const std::string& backupName) {
    std::lock_guard<std::mutex> lock(backupMutex);

    fs::path backupPath = fs::path(worldPath) / "backups" / backupName;
    if (!fs::exists(backupPath)) {
        std::cerr << "[BackupManager] Backup not found: " << backupName << std::endl;
        return;
    }

    // ⭐ Restaurar en 3 pasos para no destruir el mundo si la copia falla:
    // 1) copiar el backup a un staging temporal, 2) recién entonces borrar los
    // datos actuales, 3) mover el staging a su lugar (renames, casi atómico).
    fs::path stagingPath = fs::path(worldPath) / "_restore_staging";
    try {
        // Paso 1: copiar backup a staging (si falla, el mundo queda intacto)
        fs::remove_all(stagingPath);
        fs::create_directories(stagingPath);
        for (const auto& entry : fs::directory_iterator(backupPath)) {
            fs::copy(entry.path(), stagingPath / entry.path().filename(),
                     fs::copy_options::recursive | fs::copy_options::overwrite_existing);
        }

        // Paso 2: borrar datos actuales (excepto backups y el staging)
        for (const auto& entry : fs::directory_iterator(worldPath)) {
            const auto name = entry.path().filename();
            if (name != "backups" && name != "_restore_staging") {
                fs::remove_all(entry.path());
            }
        }

        // Paso 3: mover contenido del staging al mundo (renames rápidos)
        for (const auto& entry : fs::directory_iterator(stagingPath)) {
            fs::rename(entry.path(), fs::path(worldPath) / entry.path().filename());
        }
        fs::remove_all(stagingPath);

        std::cout << "[BackupManager] Restored backup: " << backupName << std::endl;
    } catch (const fs::filesystem_error& e) {
        std::cerr << "[BackupManager] Restore failed: " << e.what() << std::endl;
        std::error_code ec;
        fs::remove_all(stagingPath, ec);
    }
}

// ============================================================================
// WORLD SAVE MANAGER IMPLEMENTATION
// ============================================================================

WorldSaveManager::WorldSaveManager(const std::string& path, const std::string& name, uint64_t seed)
    : worldPath(path), worldName(name), worldSeed(seed), saveVersion(SAVE_VERSION),
      journal(path), backupManager(path), savingActive(false),
      totalChunksSaved(0), totalBytesSaved(0), totalChunksLoaded(0) {

    lastAutoSave = std::chrono::steady_clock::now();
}

WorldSaveManager::~WorldSaveManager() {
    shutdown();
}

bool WorldSaveManager::initialize() {
    std::cout << "[WorldSaveManager] Initializing for world: " << worldName << std::endl;

    // ========================================================================
    // VERSION DEL MUNDO EN DISCO (para migrar los IDs de bloque)
    // ========================================================================
    // saveVersion se inicializaba SIEMPRE a SAVE_VERSION, sin mirar el disco:
    // un mundo viejo se declaraba a si mismo "actual" y la migracion de IDs no
    // se aplicaba nunca, asi que se cargaria con unos bloques cambiados por
    // otros (el 11 era "tablones" y hoy es "grava").
    //
    // La version se guarda en un fichero propio. Si el mundo YA EXISTE pero no
    // lo tiene, es anterior a la reordenacion de IDs.
    {
        const std::string versionFile = worldPath + "/save_version.txt";
        const bool mundoExiste = fs::exists(worldPath + "/regions");

        if (fs::exists(versionFile)) {
            std::ifstream in(versionFile);
            int v = 0;
            if (in >> v && v > 0) saveVersion = v;
            else                  saveVersion = SAVE_VERSION_LEGACY_IDS;
        } else if (mundoExiste) {
            saveVersion = SAVE_VERSION_LEGACY_IDS;   // mundo previo a la v3
        } else {
            saveVersion = SAVE_VERSION;              // mundo nuevo
        }

        if (saveVersion <= SAVE_VERSION_LEGACY_IDS) {
            std::cout << "[WorldSaveManager] Mundo en formato v" << saveVersion
                      << ": se migraran los IDs de bloque al cargar."
                      << std::endl;
        }
    }

    // Create world directory
    fs::create_directories(worldPath);
    fs::create_directories(worldPath + "/regions");



    // Check for crash recovery
    journal.recover();

    // Start save threads
    savingActive.store(true);
    for (int i = 0; i < SAVE_THREAD_COUNT; i++) {
        saveThreads.emplace_back(&WorldSaveManager::saveThreadWorker, this);
    }

    std::cout << "[WorldSaveManager] Initialized with " << SAVE_THREAD_COUNT << " save threads" << std::endl;
    return true;
}

void WorldSaveManager::abandon() {
    std::cout << "[WorldSaveManager] Abandonando (el mundo se va a borrar)..." << std::endl;

    // Descartar lo pendiente: no se escribe nada.
    {
        std::lock_guard<std::mutex> lock(dirtyMutex);
        dirtyChunks.clear();
    }

    // Parar los hilos de guardado.
    savingActive.store(false);
    saveQueue.clear();
    for (auto& thread : saveThreads) {
        if (thread.joinable()) thread.join();
    }
    saveThreads.clear();

    // Soltar los ficheros de region: es LO IMPORTANTE. Mientras sigan
    // abiertos, Windows rechaza borrarlos.
    {
        std::lock_guard<std::mutex> lock(regionCacheMutex);
        regionCache.clear();
    }

    std::cout << "[WorldSaveManager] Handles liberados." << std::endl;
}

void WorldSaveManager::shutdown() {
    std::cout << "[WorldSaveManager] Shutting down..." << std::endl;

    // Save all dirty chunks
    saveAllDirtyChunks();

    // Stop save threads
    savingActive.store(false);
    for (auto& thread : saveThreads) {
        if (thread.joinable()) {
            thread.join();
        }
    }

    // Flush all regions
    flushAll();

    // Sellar la version SOLO ahora: los chunks ya se han reescrito con los IDs
    // nuevos. Hacerlo en initialize() era peligroso —si el juego se cerraba de
    // golpe, quedaban chunks sin migrar pero el mundo ya figuraba como v3 y no
    // se volverian a traducir nunca.
    {
        std::ofstream out(worldPath + "/save_version.txt", std::ios::trunc);
        if (out) out << SAVE_VERSION << std::endl;
    }

    std::cout << "[WorldSaveManager] Shutdown complete" << std::endl;
}

std::pair<int, int> WorldSaveManager::getRegionCoords(int chunkX, int chunkZ) {
    int regionX = chunkX >> 5; // Divide by 32
    int regionZ = chunkZ >> 5;
    if (chunkX < 0 && (chunkX & 31) != 0) regionX--;
    if (chunkZ < 0 && (chunkZ & 31) != 0) regionZ--;
    return {regionX, regionZ};
}

RegionFile* WorldSaveManager::getOrCreateRegion(int regionX, int regionZ) {
    std::lock_guard<std::mutex> lock(regionCacheMutex);

    auto key = std::make_pair(regionX, regionZ);
    auto it = regionCache.find(key);

    if (it != regionCache.end()) {
        return it->second.get();
    }

    // Create new region file
    std::stringstream ss;
    ss << worldPath << "/regions/r." << regionX << "." << regionZ << ".vxr";
    std::string regionPath = ss.str();

    auto region = std::make_unique<RegionFile>(regionPath, worldName, worldSeed);
    if (!region->open()) {
        std::cerr << "[WorldSaveManager] Failed to open region: " << regionPath << std::endl;
        return nullptr;
    }

    RegionFile* ptr = region.get();
    regionCache[key] = std::move(region);
    regionesInexistentes.erase(key);
    return ptr;
}

// ⭐ BUSCAR UNA REGION SOLO PARA LEER: SI NO EXISTE, NO SE CREA.
//
// loadChunk y chunkExists usaban getOrCreateRegion, asi que cada chunk que
// el juego intentaba cargar en una region sin nada guardado CREABA su archivo
// (12 KB de cabecera y tablas vacias) y lo dejaba abierto. MEDIDO: el mundo
// "Survival" tenia 5 regiones .vxr vacias de 12.292 bytes y "Nuevo Mundo" 2
// (sin un solo chunk dentro). Ahora solo se crea al GUARDAR.
// El "no existe" se recuerda para no preguntar al disco en cada chunk.
RegionFile* WorldSaveManager::getRegionIfExists(int regionX, int regionZ) {
    const auto key = std::make_pair(regionX, regionZ);
    {
        std::lock_guard<std::mutex> lock(regionCacheMutex);
        auto it = regionCache.find(key);
        if (it != regionCache.end()) return it->second.get();
        if (regionesInexistentes.count(key)) return nullptr;
    }
    std::stringstream ss;
    ss << worldPath << "/regions/r." << regionX << "." << regionZ << ".vxr";
    std::error_code ec;
    if (!fs::exists(ss.str(), ec)) {
        std::lock_guard<std::mutex> lock(regionCacheMutex);
        // Puede haberse creado entre medias (un guardado de otro hilo).
        if (regionCache.find(key) == regionCache.end()) regionesInexistentes[key] = true;
        auto it = regionCache.find(key);
        return (it != regionCache.end()) ? it->second.get() : nullptr;
    }
    return getOrCreateRegion(regionX, regionZ);   // existe: se abre (no se crea)
}

void WorldSaveManager::saveThreadWorker() {
    while (savingActive.load()) {
        SaveTask task(0, 0, std::vector<uint8_t>(), ChunkMetadata());

        if (saveQueue.pop(task, 100)) {
            // ⭐ Una excepción aquí (bad_alloc, filesystem_error) mataría el
            // proceso entero via std::terminate: capturar y seguir.
            try {
                // Get region coordinates
                auto [regionX, regionZ] = getRegionCoords(task.chunkX, task.chunkZ);
                int localX = task.chunkX & 31;
                int localZ = task.chunkZ & 31;

                // Get or create region
                RegionFile* region = getOrCreateRegion(regionX, regionZ);
                if (!region) continue;

                // Journal transaction
                std::stringstream ss;
                ss << "SAVE_CHUNK " << task.chunkX << " " << task.chunkZ;
                journal.beginTransaction(ss.str());

                // Save chunk
                bool success = region->saveChunk(localX, localZ, task.data);

                if (success) {
                    totalChunksSaved.fetch_add(1);
                    totalBytesSaved.fetch_add(task.data.size());
                    markChunkClean(task.chunkX, task.chunkZ);
                }

                journal.endTransaction();
            } catch (const std::exception& e) {
                std::cerr << "[SaveThread] Error guardando chunk (" << task.chunkX
                          << "," << task.chunkZ << "): " << e.what() << std::endl;
            }
        }
    }
}

void WorldSaveManager::saveChunkAsync(int chunkX, int chunkZ, const void* blockData, size_t blockDataSize, const ChunkMetadata& metadata) {
    // Serialize chunk
    std::vector<uint8_t> serialized = serializer.serialize(chunkX, chunkZ, blockData, blockDataSize, metadata);

    // Queue for async save
    SaveTask task(chunkX, chunkZ, std::move(serialized), metadata);
    saveQueue.push(std::move(task));

    // Update metadata
    {
        std::lock_guard<std::mutex> lock(metadataMutex);
        chunkMetadata[{chunkX, chunkZ}] = metadata;
    }
}

void WorldSaveManager::saveChunkSync(int chunkX, int chunkZ, const void* blockData, size_t blockDataSize, const ChunkMetadata& metadata) {
    // Serialize chunk
    std::vector<uint8_t> serialized = serializer.serialize(chunkX, chunkZ, blockData, blockDataSize, metadata);

    // Get region coordinates
    auto [regionX, regionZ] = getRegionCoords(chunkX, chunkZ);
    int localX = chunkX & 31;
    int localZ = chunkZ & 31;

    // Get or create region
    RegionFile* region = getOrCreateRegion(regionX, regionZ);
    if (!region) return;

    // Save immediately
    journal.beginTransaction("SAVE_CHUNK_SYNC");
    bool success = region->saveChunk(localX, localZ, serialized);
    journal.endTransaction();

    if (success) {
        totalChunksSaved.fetch_add(1);
        totalBytesSaved.fetch_add(serialized.size());
        markChunkClean(chunkX, chunkZ);

        // Update metadata
        std::lock_guard<std::mutex> lock(metadataMutex);
        chunkMetadata[{chunkX, chunkZ}] = metadata;
    }
}

bool WorldSaveManager::loadChunk(int chunkX, int chunkZ, void* blockDataOut, size_t blockDataSize, ChunkMetadata& metadataOut) {
    // Get region coordinates
    auto [regionX, regionZ] = getRegionCoords(chunkX, chunkZ);
    int localX = chunkX & 31;
    int localZ = chunkZ & 31;

    // Get region (sin crearla: leer no debe dejar archivos vacios)
    RegionFile* region = getRegionIfExists(regionX, regionZ);
    if (!region) return false;

    // Load chunk data
    std::vector<uint8_t> data = region->loadChunk(localX, localZ);
    if (data.empty()) return false;

    // Deserialize
    bool success = serializer.deserialize(data, blockDataOut, blockDataSize, metadataOut);

    if (success) {
        totalChunksLoaded.fetch_add(1);

        // Update metadata
        std::lock_guard<std::mutex> lock(metadataMutex);
        chunkMetadata[{chunkX, chunkZ}] = metadataOut;
    }

    return success;
}

bool WorldSaveManager::chunkExists(int chunkX, int chunkZ) {
    auto [regionX, regionZ] = getRegionCoords(chunkX, chunkZ);
    int localX = chunkX & 31;
    int localZ = chunkZ & 31;

    RegionFile* region = getRegionIfExists(regionX, regionZ);
    if (!region) return false;

    return region->hasChunk(localX, localZ);
}

void WorldSaveManager::markChunkDirty(int chunkX, int chunkZ) {
    std::lock_guard<std::mutex> lock(dirtyMutex);
    dirtyChunks.insert(packChunkCoords(chunkX, chunkZ));
}

void WorldSaveManager::markChunkClean(int chunkX, int chunkZ) {
    std::lock_guard<std::mutex> lock(dirtyMutex);
    dirtyChunks.erase(packChunkCoords(chunkX, chunkZ));
}

bool WorldSaveManager::isChunkDirty(int chunkX, int chunkZ) {
    std::lock_guard<std::mutex> lock(dirtyMutex);
    return dirtyChunks.count(packChunkCoords(chunkX, chunkZ)) > 0;
}

ChunkMetadata* WorldSaveManager::getChunkMetadata(int chunkX, int chunkZ) {
    std::lock_guard<std::mutex> lock(metadataMutex);
    auto it = chunkMetadata.find({chunkX, chunkZ});
    return (it != chunkMetadata.end()) ? &it->second : nullptr;
}

void WorldSaveManager::saveAllDirtyChunks() {
    std::cout << "[WorldSaveManager] Saving all dirty chunks..." << std::endl;

    // Wait for queue to empty
    while (saveQueue.size() > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    std::cout << "[WorldSaveManager] All dirty chunks saved" << std::endl;
}

void WorldSaveManager::flushAll() {
    std::lock_guard<std::mutex> lock(regionCacheMutex);
    for (auto& pair : regionCache) {
        pair.second->flush();
    }
}

void WorldSaveManager::updateAutoSave() {
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - lastAutoSave).count();

    if (elapsed >= AUTO_SAVE_INTERVAL) {
        std::cout << "[WorldSaveManager] Auto-save triggered" << std::endl;
        saveAllDirtyChunks();
        lastAutoSave = now;
    }
}

void WorldSaveManager::createBackup(const std::string& name) {
    backupManager.createBackup(name);
}

void WorldSaveManager::restoreBackup(const std::string& name) {
    backupManager.restoreBackup(name);
}

WorldSaveManager::Statistics WorldSaveManager::getStatistics() const {
    Statistics stats;
    stats.chunksSaved = totalChunksSaved.load();
    stats.chunksLoaded = totalChunksLoaded.load();
    stats.bytesSaved = totalBytesSaved.load();
    stats.bytesLoaded = 0; // TODO: track
    {
        std::lock_guard<std::mutex> lock(dirtyMutex);
        stats.dirtyChunkCount = dirtyChunks.size();
    }
    {
        std::lock_guard<std::mutex> lock(regionCacheMutex);
        stats.regionCount = regionCache.size();
    }
    stats.queuedSaves = saveQueue.size();
    return stats;
}

} // namespace SaveSystem
} // namespace VoxelWorld
