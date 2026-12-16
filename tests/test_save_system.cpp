#include <doctest/doctest.h>

// SimpleLZ4 y legacyCRC32v1 tienen enlace interno en SaveSystem.cpp, así que
// el test incluye la unidad de traducción entera en lugar de enlazarla. Por eso
// el target de tests NO enlaza SaveSystem.cpp (evita símbolos duplicados).
#include "SaveSystem.cpp"

#include <random>

using namespace VoxelWorld::SaveSystem;

static bool roundTrips(const std::vector<uint8_t>& original) {
    auto compressed = SimpleLZ4::compress(original.data(), original.size());
    auto restored = SimpleLZ4::decompress(compressed.data(), compressed.size(), original.size());
    return restored == original;
}

// ============================================================================
// Compresión RLE (formato v2)
// ============================================================================
// Regresión: en v1 el byte 0xFF se emitía crudo como literal y el descompresor
// lo leía como marcador de run, desplazando el resto del chunk. Cualquier
// BlockType cuyo byte valiera 255 destruía el chunk al recargarlo.

TEST_CASE("RLE: round-trip con literales 0xFF") {
    CHECK(roundTrips({0x01, 0xFF, 0x02}));
    CHECK(roundTrips({0xFF}));
    CHECK(roundTrips({0xFF, 0xFF}));
    CHECK(roundTrips({0xFF, 0xFF, 0xFF}));       // justo bajo el umbral de run
    CHECK(roundTrips({0xFF, 0xFF, 0xFF, 0xFF})); // justo en el umbral
}

TEST_CASE("RLE: round-trip con runs largos") {
    CHECK(roundTrips(std::vector<uint8_t>(100, 0xFF)));
    CHECK(roundTrips(std::vector<uint8_t>(1000, 0xFF)));  // supera el max de 255 por run
    CHECK(roundTrips(std::vector<uint8_t>(500, 0x00)));
    CHECK(roundTrips(std::vector<uint8_t>(255, 0x07)));
    CHECK(roundTrips(std::vector<uint8_t>(256, 0x07)));
}

TEST_CASE("RLE: round-trip con datos tipo chunk") {
    std::vector<uint8_t> chunk(65536, 0x00);
    for (int i = 1000; i < 2000; i++) chunk[i] = 0x03;
    chunk[5000] = 0xFF;
    chunk[5001] = 0xFF;
    for (int i = 9000; i < 9010; i++) chunk[i] = 0xFF;
    CHECK(roundTrips(chunk));
}

TEST_CASE("RLE: round-trip con datos aleatorios (peor caso, sin runs)") {
    std::mt19937 rng(42);
    std::vector<uint8_t> random(10000);
    for (auto& b : random) b = static_cast<uint8_t>(rng() & 0xFF);
    CHECK(roundTrips(random));
}

TEST_CASE("RLE: buffer vacio") {
    CHECK(roundTrips({}));
}

TEST_CASE("RLE: comprime de verdad los datos repetitivos") {
    std::vector<uint8_t> uniform(65536, 0x00);
    auto compressed = SimpleLZ4::compress(uniform.data(), uniform.size());
    CHECK(compressed.size() < uniform.size() / 10);
}

// ============================================================================
// Descompresión defensiva
// ============================================================================

TEST_CASE("RLE: rechaza marcador truncado") {
    std::vector<uint8_t> bad = {0x01, 0x02, 0xFF};
    CHECK(SimpleLZ4::decompress(bad.data(), bad.size(), 100).empty());
}

TEST_CASE("RLE: rechaza expansion mayor que dstSize") {
    // 100 runs de 255 bytes = 25500 bytes de salida declarados para un destino de 50
    std::vector<uint8_t> bomb;
    for (int i = 0; i < 100; i++) {
        bomb.push_back(0xFF);
        bomb.push_back(255);
        bomb.push_back(0xAA);
    }
    CHECK(SimpleLZ4::decompress(bomb.data(), bomb.size(), 50).empty());
}

TEST_CASE("RLE legacy v1: lee el formato viejo y respeta dstSize") {
    std::vector<uint8_t> v1 = {0xFF, 200, 0x07, 0x01, 0x02};  // run de 200 + 2 literales
    auto ok = SimpleLZ4::decompressLegacyV1(v1.data(), v1.size(), 202);
    REQUIRE(ok.size() == 202);
    CHECK(ok[0] == 0x07);
    CHECK(ok[199] == 0x07);
    CHECK(ok[200] == 0x01);

    CHECK(SimpleLZ4::decompressLegacyV1(v1.data(), v1.size(), 100).empty());
}

// ============================================================================
// CRC32
// ============================================================================
// Regresión: el CRC de v1 usaba una tabla vacía y un algoritmo degenerado, así
// que una corrupción de un byte pasaba desapercibida.

TEST_CASE("CRC32: coincide con el vector de verificacion estandar") {
    const char* s = "123456789";
    CHECK(CompressionSystem::calculateCRC32(reinterpret_cast<const uint8_t*>(s), 9) == 0xCBF43926u);
}

TEST_CASE("CRC32: detecta cambios de un solo bit") {
    std::vector<uint8_t> a(1000, 0x42);
    auto b = a;
    b[500] ^= 0x01;
    CHECK(CompressionSystem::calculateCRC32(a.data(), a.size()) !=
          CompressionSystem::calculateCRC32(b.data(), b.size()));
}

// ============================================================================
// ChunkSerializer
// ============================================================================

TEST_CASE("ChunkSerializer: round-trip completo preserva datos y metadata") {
    ChunkSerializer ser;

    std::vector<uint8_t> blockData(65536, 0x00);
    for (int i = 0; i < 100; i++) blockData[i * 300] = static_cast<uint8_t>(i % 32);
    blockData[123] = 0xFF;  // el caso que corrompía chunks en v1
    blockData[124] = 0xFF;

    ChunkMetadata meta{};
    meta.lastModified = 12345;
    meta.blockChanges = 7;

    auto serialized = ser.serialize(3, -5, blockData.data(), blockData.size(), meta);
    REQUIRE(ser.validate(serialized));

    std::vector<uint8_t> out(65536, 0xCC);
    ChunkMetadata metaOut{};
    REQUIRE(ser.deserialize(serialized, out.data(), out.size(), metaOut));

    CHECK(out == blockData);
    CHECK(metaOut.lastModified == 12345);
    CHECK(metaOut.blockChanges == 7);
}

TEST_CASE("ChunkSerializer: rechaza datos corruptos sin leer fuera del buffer") {
    ChunkSerializer ser;
    std::vector<uint8_t> blockData(65536, 0x05);
    ChunkMetadata meta{};
    auto serialized = ser.serialize(0, 0, blockData.data(), blockData.size(), meta);

    std::vector<uint8_t> out(65536);
    ChunkMetadata metaOut{};

    SUBCASE("un byte alterado dispara el CRC") {
        auto corrupted = serialized;
        // v5: un chunk uniforme comprime a ~10 bytes, asi que el byte a
        // alterar se elige DENTRO del flujo (antes era fijo, +10).
        REQUIRE(serialized.size() > sizeof(ChunkSaveHeader) + 1);
        corrupted[sizeof(ChunkSaveHeader) + (serialized.size() - sizeof(ChunkSaveHeader)) / 2] ^= 0x55;
        CHECK_FALSE(ser.deserialize(corrupted, out.data(), out.size(), metaOut));
    }

    SUBCASE("compressedSize gigante se rechaza (antes: over-read de heap)") {
        auto oversized = serialized;
        reinterpret_cast<ChunkSaveHeader*>(oversized.data())->compressedSize = 0xFFFFFF00u;
        CHECK_FALSE(ser.deserialize(oversized, out.data(), out.size(), metaOut));
    }

    SUBCASE("buffer truncado se rechaza") {
        auto truncated = serialized;
        truncated.resize(sizeof(ChunkSaveHeader) + 5);
        CHECK_FALSE(ser.deserialize(truncated, out.data(), out.size(), metaOut));
    }

    SUBCASE("magic invalido se rechaza") {
        auto badMagic = serialized;
        badMagic[0] = 'X';
        CHECK_FALSE(ser.deserialize(badMagic, out.data(), out.size(), metaOut));
    }

    SUBCASE("version futura se rechaza") {
        auto futureVer = serialized;
        reinterpret_cast<ChunkSaveHeader*>(futureVer.data())->version = 99;
        CHECK_FALSE(ser.deserialize(futureVer, out.data(), out.size(), metaOut));
    }

    SUBCASE("buffer mas corto que el header se rechaza") {
        std::vector<uint8_t> tiny(4, 0);
        CHECK_FALSE(ser.deserialize(tiny, out.data(), out.size(), metaOut));
    }
}

TEST_CASE("ChunkSerializer: rechaza destino de tamano distinto al guardado") {
    ChunkSerializer ser;
    std::vector<uint8_t> blockData(1024, 0x09);
    ChunkMetadata meta{};
    auto serialized = ser.serialize(0, 0, blockData.data(), blockData.size(), meta);

    std::vector<uint8_t> wrongSize(2048);
    ChunkMetadata metaOut{};
    CHECK_FALSE(ser.deserialize(serialized, wrongSize.data(), wrongSize.size(), metaOut));
}

// ============================================================================
// ⭐ v5: CodecPaleta, compatibilidad con v4 y reuso del espacio de la region
// ============================================================================

namespace {
// Un chunk "de verdad": 16 x 512 x 16 enteros de 4 bytes (BlockType es un
// enum), layout [x][y][z]. Piedra abajo con vetas, tierra, pasto, aire.
std::vector<uint32_t> chunkDePrueba(uint32_t semilla) {
    const int H = 512;
    std::vector<uint32_t> c((size_t)16 * H * 16, 0);
    std::mt19937 rng(semilla);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) {
            const int suelo = 60 + (int)(rng() % 6);
            for (int y = 0; y < suelo; ++y) {
                uint32_t b = (y < suelo - 4) ? 3u : 2u;               // piedra / tierra
                if (y < suelo - 4 && rng() % 40 == 0) b = 70u + rng() % 5;  // vetas
                if (y == suelo - 1) b = 1u;                              // pasto
                c[((size_t)x * H + y) * 16 + z] = b;
            }
            if (rng() % 9 == 0) c[((size_t)x * H + suelo) * 16 + z] = 0x00FF00FFu;  // bytes 0xFF
        }
    return c;
}

// Serializa como lo hacia la v4 (RLE de bytes), para probar que se sigue leyendo.
std::vector<uint8_t> serializarComoV4(const void* datos, size_t n, int cx, int cz) {
    auto comp = SimpleLZ4::compress((const uint8_t*)datos, n);
    ChunkSaveHeader h;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, "CHNK", 4);
    h.version = 4;
    h.compressedSize = (uint32_t)comp.size();
    h.uncompressedSize = (uint32_t)n;
    h.crc32 = CompressionSystem::calculateCRC32(comp.data(), comp.size());
    h.flags = 0x01;
    h.chunkX = cx;
    h.chunkZ = cz;
    std::vector<uint8_t> r(sizeof(h));
    memcpy(r.data(), &h, sizeof(h));
    r.insert(r.end(), comp.begin(), comp.end());
    return r;
}
} // namespace

TEST_CASE("CodecPaleta: ida y vuelta exacta en chunks reales y casos borde") {
    for (uint32_t s = 1; s <= 5; ++s) {
        auto c = chunkDePrueba(s);
        const size_t n = c.size() * 4;
        auto comp = CodecPaleta::comprimir((const uint8_t*)c.data(), n);
        auto back = CodecPaleta::descomprimir(comp.data(), comp.size(), n);
        REQUIRE(back.size() == n);
        CHECK(memcmp(back.data(), c.data(), n) == 0);
    }
    // Anchos 1 y 2, tamanos sin multiplo de 256, todo distinto, vacio.
    std::mt19937 rng(7);
    for (size_t n : {size_t(1), size_t(3), size_t(6), size_t(255), size_t(1000), size_t(4096), size_t(65537)}) {
        std::vector<uint8_t> v(n);
        for (auto& b : v) b = (uint8_t)(rng() % 3 == 0 ? rng() : 7);
        auto comp = CodecPaleta::comprimir(v.data(), n);
        CHECK(CodecPaleta::descomprimir(comp.data(), comp.size(), n) == v);
    }
    auto vacio = CodecPaleta::comprimir(nullptr, 0);
    CHECK(CodecPaleta::descomprimir(vacio.data(), vacio.size(), 0).empty());
}

TEST_CASE("CodecPaleta: comprime un chunk tipico al menos 20 veces mas que el RLE v4") {
    auto c = chunkDePrueba(11);
    const size_t n = c.size() * 4;
    auto v5 = CodecPaleta::comprimir((const uint8_t*)c.data(), n);
    auto v4 = SimpleLZ4::compress((const uint8_t*)c.data(), n);
    MESSAGE("chunk 16x512x16: crudo=" << n << " v4=" << v4.size() << " v5=" << v5.size());
    CHECK(v5.size() * 20 < v4.size());
}

TEST_CASE("CodecPaleta: rechaza flujos corruptos sin salirse del buffer") {
    auto c = chunkDePrueba(3);
    const size_t n = c.size() * 4;
    auto comp = CodecPaleta::comprimir((const uint8_t*)c.data(), n);
    // Truncado en cualquier punto: nunca devuelve un chunk "valido".
    for (size_t corte = 0; corte < comp.size(); corte += 1 + comp.size() / 97)
        CHECK(CodecPaleta::descomprimir(comp.data(), corte, n).empty());
    // Basura al final, ancho invalido, orden invalido, destino de otro tamano.
    auto mas = comp; mas.push_back(0);
    CHECK(CodecPaleta::descomprimir(mas.data(), mas.size(), n).empty());
    auto ancho = comp; ancho[1] = 3;
    CHECK(CodecPaleta::descomprimir(ancho.data(), ancho.size(), n).empty());
    auto orden = comp; orden[2] = 9;
    CHECK(CodecPaleta::descomprimir(orden.data(), orden.size(), n).empty());
    CHECK(CodecPaleta::descomprimir(comp.data(), comp.size(), n / 2).empty());
    // Bytes al azar: no revienta (y casi nunca cuadra; si cuadra, del tamano justo).
    std::mt19937 rng(99);
    for (int i = 0; i < 200; ++i) {
        auto r = comp;
        r[4 + rng() % (r.size() - 4)] ^= (uint8_t)(1 + rng() % 255);
        auto out = CodecPaleta::descomprimir(r.data(), r.size(), n);
        CHECK((out.empty() || out.size() == n));
    }
}

TEST_CASE("ChunkSerializer: escribe v5 y SIGUE LEYENDO los chunks v4 guardados antes") {
    ChunkSerializer ser;
    auto c = chunkDePrueba(21);
    const size_t n = c.size() * 4;
    ChunkMetadata meta{};

    auto v5 = ser.serialize(1, 2, c.data(), n, meta);
    ChunkSaveHeader h5;
    memcpy(&h5, v5.data(), sizeof(h5));
    CHECK(h5.version == (uint32_t)SAVE_VERSION);
    CHECK(SAVE_VERSION >= SAVE_VERSION_CODEC_PALETA);

    auto v4 = serializarComoV4(c.data(), n, 1, 2);
    MESSAGE("serializado: v4=" << v4.size() << " B  v5=" << v5.size() << " B");
    CHECK(v5.size() * 20 < v4.size());

    for (const auto* datos : {&v5, &v4}) {
        std::vector<uint32_t> out(c.size(), 0xCDCDCDCDu);
        ChunkMetadata mo{};
        REQUIRE(ser.validate(*datos));
        REQUIRE(ser.deserialize(*datos, out.data(), n, mo));
        CHECK(out == c);
    }
}

TEST_CASE("ChunkSerializer: datos sin estructura caen al RLE de bytes y vuelven igual") {
    ChunkSerializer ser;
    std::mt19937 rng(5);
    std::vector<uint8_t> ruido(65536);
    for (auto& b : ruido) b = (uint8_t)rng();
    ChunkMetadata meta{};
    auto s = ser.serialize(0, 0, ruido.data(), ruido.size(), meta);
    std::vector<uint8_t> out(ruido.size());
    ChunkMetadata mo{};
    REQUIRE(ser.deserialize(s, out.data(), out.size(), mo));
    CHECK(out == ruido);
}

TEST_CASE("RegionFile: reescribir chunks reutiliza el espacio en vez de crecer sin fin") {
    namespace fsys = std::filesystem;
    const fsys::path dir = fsys::temp_directory_path() / "vw_test_region_reuso";
    std::error_code ec;
    fsys::remove_all(dir, ec);
    fsys::create_directories(dir);
    const std::string ruta = (dir / "r.0.0.vxr").string();

    ChunkSerializer ser;
    ChunkMetadata meta{};
    std::vector<std::vector<uint32_t>> ultimos(8);
    uintmax_t tamTrasPrimeraVuelta = 0;
    {
        RegionFile reg(ruta, "prueba", 1);
        REQUIRE(reg.open());
        // 30 vueltas reescribiendo los mismos 8 chunks, con volcado entre medias
        // (como el autoguardado), igual que un jugador que vuelve a tocarlos.
        for (int vuelta = 0; vuelta < 30; ++vuelta) {
            for (int i = 0; i < 8; ++i) {
                ultimos[i] = chunkDePrueba(1000u + (uint32_t)(vuelta * 8 + i));
                auto d = ser.serialize(i, 0, ultimos[i].data(), ultimos[i].size() * 4, meta);
                REQUIRE(reg.saveChunk(i, 0, d));
            }
            reg.flush();
            if (vuelta == 0) tamTrasPrimeraVuelta = fsys::file_size(ruta);
        }
    }
    const uintmax_t tamFinal = fsys::file_size(ruta);
    MESSAGE("region: tras 1 vuelta=" << tamTrasPrimeraVuelta << " B, tras 30=" << tamFinal << " B");
    // Sin reuso crecia ~30x. Con reuso, como mucho el doble (los sitios
    // pendientes de una vuelta se liberan en la siguiente).
    CHECK(tamFinal <= tamTrasPrimeraVuelta * 2 + 4096);

    // Y todo se relee bien tras cerrar y reabrir (recortes incluidos).
    {
        RegionFile reg(ruta, "prueba", 1);
        REQUIRE(reg.open());
        for (int i = 0; i < 8; ++i) {
            auto d = reg.loadChunk(i, 0);
            std::vector<uint32_t> out(ultimos[i].size());
            ChunkMetadata mo{};
            REQUIRE(ser.deserialize(d, out.data(), out.size() * 4, mo));
            CHECK(out == ultimos[i]);
        }
        // Reescribir tras reabrir tambien reusa (los huecos se recalculan de la tabla).
        for (int i = 0; i < 8; ++i) {
            auto d = ser.serialize(i, 0, ultimos[i].data(), ultimos[i].size() * 4, meta);
            REQUIRE(reg.saveChunk(i, 0, d));
        }
    }
    CHECK(fsys::file_size(ruta) <= tamFinal + 4096);
    fsys::remove_all(dir, ec);
}

TEST_CASE("RegionFile: una region v4 con chunks rellenos a 4 KB se lee y se mezcla con v5") {
    namespace fsys = std::filesystem;
    const fsys::path dir = fsys::temp_directory_path() / "vw_test_region_v4";
    std::error_code ec;
    fsys::remove_all(dir, ec);
    fsys::create_directories(dir);
    const std::string ruta = (dir / "r.0.0.vxr").string();

    // Region escrita a mano con el formato de antes: cabecera v4, chunks v4
    // al final, cada uno relleno hasta 4096.
    auto a = chunkDePrueba(31), b = chunkDePrueba(32);
    auto da = serializarComoV4(a.data(), a.size() * 4, 0, 0);
    auto db = serializarComoV4(b.data(), b.size() * 4, 1, 0);
    {
        RegionHeader h;
        memset(&h, 0, sizeof(h));
        memcpy(h.magic, "VXRF", 4);
        h.version = 4;
        std::vector<uint32_t> off(1024, 0), tam(1024, 0);
        const uint32_t inicio = (uint32_t)(sizeof(RegionHeader) + 2 * 1024 * 4);
        off[0] = inicio;
        tam[0] = (uint32_t)da.size();
        const uint32_t sa = (uint32_t)((da.size() + 4095) / 4096 * 4096);
        off[1] = inicio + sa;
        tam[1] = (uint32_t)db.size();
        std::ofstream f(ruta, std::ios::binary);
        f.write((const char*)&h, sizeof(h));
        f.write((const char*)off.data(), 4096);
        f.write((const char*)tam.data(), 4096);
        std::vector<uint8_t> pa(da), pb(db);
        pa.resize(sa, 0);
        pb.resize((db.size() + 4095) / 4096 * 4096, 0);
        f.write((const char*)pa.data(), (std::streamsize)pa.size());
        f.write((const char*)pb.data(), (std::streamsize)pb.size());
    }
    ChunkSerializer ser;
    ChunkMetadata meta{};
    {
        RegionFile reg(ruta, "prueba", 1);
        REQUIRE(reg.open());
        std::vector<uint32_t> out(a.size());
        ChunkMetadata mo{};
        REQUIRE(ser.deserialize(reg.loadChunk(0, 0), out.data(), out.size() * 4, mo));
        CHECK(out == a);
        // Se reescribe el chunk 0 en v5 (como al volver a tocarlo).
        auto n = ser.serialize(0, 0, a.data(), a.size() * 4, meta);
        REQUIRE(reg.saveChunk(0, 0, n));
    }
    {
        RegionFile reg(ruta, "prueba", 1);
        REQUIRE(reg.open());
        std::vector<uint32_t> out(a.size());
        ChunkMetadata mo{};
        REQUIRE(ser.deserialize(reg.loadChunk(0, 0), out.data(), out.size() * 4, mo));
        CHECK(out == a);
        REQUIRE(ser.deserialize(reg.loadChunk(1, 0), out.data(), out.size() * 4, mo));
        CHECK(out == b);
    }
    fsys::remove_all(dir, ec);
}

TEST_CASE("WorldSaveManager: leer un chunk que no esta guardado no crea archivos de region") {
    namespace fsys = std::filesystem;
    const fsys::path dir = fsys::temp_directory_path() / "vw_test_sin_regiones";
    std::error_code ec;
    fsys::remove_all(dir, ec);
    {
        WorldSaveManager m(dir.string(), "prueba", 1);
        REQUIRE(m.initialize());
        std::vector<uint8_t> buf(1024);
        ChunkMetadata mo{};
        for (int x = -100; x <= 100; x += 10)
            for (int z = -100; z <= 100; z += 10) {
                CHECK_FALSE(m.loadChunk(x, z, buf.data(), buf.size(), mo));
                CHECK_FALSE(m.chunkExists(x, z));
            }
        size_t archivos = 0;
        for (auto& e : fsys::directory_iterator(dir / "regions")) { (void)e; ++archivos; }
        CHECK(archivos == 0);

        // Guardar si crea la region, y despues se lee.
        std::vector<uint8_t> datos(1024, 9);
        ChunkMetadata meta{};
        m.saveChunkSync(5, 5, datos.data(), datos.size(), meta);
        CHECK(m.chunkExists(5, 5));
        CHECK(m.loadChunk(5, 5, buf.data(), buf.size(), mo));
        CHECK(buf == datos);
        m.shutdown();
    }
    fsys::remove_all(dir, ec);
}
