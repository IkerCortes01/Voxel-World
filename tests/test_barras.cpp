// Las tres barras del jugador (src/player/Barras.h): vida, resistencia y
// energia, y el entrenamiento de la resistencia. Cabecera sin motor: se prueba
// la de verdad.
#include "doctest/doctest.h"

#include "player/Barras.h"

using namespace BarrasJugador;

namespace {
void pasar(Estado& s, const Entradas& e, float segundos) {
    for (int i = 0; i < (int)(segundos * 60.0f + 0.5f); ++i) s.avanzar(1.0f / 60.0f, e);
}
}  // namespace

TEST_CASE("Barras: se empieza con la vida llena, la resistencia en 0 y la energia a su maximo (80)") {
    // PEDIDO: "has que la resistencia al principio este en 0".
    Estado s;
    CHECK(s.vida == 100.0f);
    CHECK(s.resistencia == 0.0f);
    CHECK(s.energia == 80.0f);
    CHECK(s.energiaMax() == 80.0f);
    CHECK(s.puedeCorrer());
    CHECK_FALSE(s.sinVida());
}

TEST_CASE("Barras: caer de poca altura no duele; de mucha, si, y mas cuanto mas alto") {
    CHECK(Estado::danoDeCaida(1.0f) == 0.0f);
    CHECK(Estado::danoDeCaida(3.5f) == 0.0f);
    CHECK(Estado::danoDeCaida(5.0f) == doctest::Approx(13.5f));
    CHECK(Estado::danoDeCaida(10.0f) > Estado::danoDeCaida(6.0f));
    Estado s;
    s.aterrizar(3.0f);
    CHECK(s.vida == 100.0f);
    s.aterrizar(8.0f);
    CHECK(s.vida == doctest::Approx(100.0f - 4.5f * 9.0f));
    CHECK(s.ultimaCausa == Causa::CAIDA);
    CHECK(s.golpe == 1.0f);
    s.aterrizar(40.0f);
    CHECK(s.vida == 0.0f);          // nunca baja de cero
    CHECK(s.sinVida());
}

TEST_CASE("Barras: un animal quita vida, y despues de un rato sin dano vuelve sola") {
    Estado s;
    s.danar(30.0f, Causa::ANIMAL);
    CHECK(s.vida == doctest::Approx(70.0f));
    Entradas quieto;
    pasar(s, quieto, SIN_DANO_PARA_CURAR - 1.0f);
    CHECK(s.vida == doctest::Approx(70.0f));               // todavia no
    pasar(s, quieto, 11.0f);
    CHECK(s.vida > 76.0f);
    CHECK(s.vida < 80.0f);
    // Durmiendo, mas deprisa.
    Estado d;
    d.danar(30.0f, Causa::ANIMAL);
    Entradas dormido;
    dormido.durmiendo = true;
    pasar(d, dormido, SIN_DANO_PARA_CURAR + 10.0f);
    CHECK(d.vida > s.vida + 10.0f);
    pasar(d, dormido, 60.0f);
    CHECK(d.vida == 100.0f);                               // y no pasa de 100
}

TEST_CASE("Barras: bajo el agua aguanta 20 s y luego se ahoga; al salir recupera el aire") {
    Estado s;
    Entradas buceo;
    buceo.nadando = buceo.bajoAgua = true;
    pasar(s, buceo, AIRE_SEG - 1.0f);
    CHECK(s.vida == 100.0f);
    pasar(s, buceo, 6.0f);
    CHECK(s.vida < 75.0f);
    CHECK(s.ultimaCausa == Causa::AHOGO);
    Entradas fuera;
    pasar(s, fuera, 5.0f);
    CHECK(s.aire == doctest::Approx(AIRE_MAX));
}

// ⭐ 2026-12-22, PEDIDO: "añade una nueva estadistica, el Aire [...] al 100 cuando
// esta en tierra, y entre mas profundo en agua y cuevas y mas profundo o lo mas
// alto de altitud etc baje, solo en las partes bajas o normales esta al 100".
TEST_CASE("Aire: 100 en tierra baja y normal; baja en lo alto y en cuevas hondas") {
    CHECK(aireDelLugar(40.0f, 0.0f) == AIRE_MAX);          // bajo el nivel del mar, al aire libre
    CHECK(aireDelLugar(64.0f, 0.0f) == AIRE_MAX);          // la playa
    CHECK(aireDelLugar(140.0f, 10.0f) == AIRE_MAX);        // un cerro, o bajo un techo
    CHECK(aireDelLugar(240.0f, 0.0f) == doctest::Approx(70.0f));
    CHECK(aireDelLugar(500.0f, 0.0f) == AIRE_MIN_ALTURA);   // tope en lo mas alto
    CHECK(aireDelLugar(30.0f, 41.0f) == doctest::Approx(80.0f));   // 41 bloques de roca encima
    CHECK(aireDelLugar(10.0f, 200.0f) == AIRE_MIN_CUEVA);
    CHECK(aireDelLugar(300.0f, 0.0f) < aireDelLugar(200.0f, 0.0f));
    CHECK(aireDelLugar(20.0f, 60.0f) < aireDelLugar(20.0f, 30.0f));
}

TEST_CASE("Aire: bajo el agua se acaba antes cuanto mas hondo; fuera, va al aire del lugar") {
    CHECK(gastoDeAire(0.0f) == doctest::Approx(AIRE_POR_SEG));
    CHECK(gastoDeAire(12.0f) == doctest::Approx(2.0f * AIRE_POR_SEG));
    CHECK(gastoDeAire(100.0f) == doctest::Approx(AIRE_PROF_TOPE * AIRE_POR_SEG));
    auto tras = [](float prof, float seg) {
        Estado s;
        Entradas e; e.nadando = e.bajoAgua = true; e.profundidad = prof;
        pasar(s, e, seg);
        return s.aire;
    };
    CHECK(tras(0.0f, 10.0f) == doctest::Approx(50.0f).epsilon(0.02));
    CHECK(tras(12.0f, 10.0f) == doctest::Approx(0.0f).epsilon(0.02));
    CHECK(tras(24.0f, 5.0f) < tras(6.0f, 5.0f));
    // Subiendo a una montana alta el aire baja despacio hasta el del lugar, y
    // al bajar se recupera deprisa.
    Estado s;
    Entradas cima; cima.aireLugar = 60.0f;
    pasar(s, cima, 5.0f);
    CHECK(s.aire == doctest::Approx(85.0f).epsilon(0.02));
    pasar(s, cima, 30.0f);
    CHECK(s.aire == doctest::Approx(60.0f));
    Entradas llano;
    pasar(s, llano, 2.0f);
    CHECK(s.aire == doctest::Approx(AIRE_MAX));
    // En creativo no baja.
    Estado c;
    Entradas cr = cima; cr.creativo = true;
    pasar(c, cr, 30.0f);
    CHECK(c.aire == AIRE_MAX);
}

TEST_CASE("Aire: con el aire fino se cansa antes y recarga menos; con aire lleno, igual que siempre") {
    auto energiaTras = [](float aireLugar, bool corre) {
        Estado s;
        s.energia = 40.0f;
        Entradas e; e.aireLugar = aireLugar;
        if (corre) { e.corriendo = true; e.rapidez = 5.6f; }
        s.aire = aireLugar;
        pasar(s, e, 2.0f);
        return s.energia;
    };
    CHECK(energiaTras(AIRE_MAX, true) == doctest::Approx(40.0f - 2.0f * GASTO_CORRER).epsilon(0.02));
    CHECK(energiaTras(50.0f, true) < energiaTras(AIRE_MAX, true));
    CHECK(energiaTras(50.0f, false) < energiaTras(AIRE_MAX, false));
    CHECK(energiaTras(50.0f, false) > 40.0f);          // aun recarga
}

TEST_CASE("Nadar gasta energia como correr (doble toque de W)") {
    // PEDIDO (2026-12-22): "y gaste energia como si corrieras".
    CHECK(GASTO_NADAR == GASTO_CORRER);
    auto tras = [](bool agua) {
        Estado s;
        Entradas e; e.corriendo = true;
        if (agua) { e.nadando = true; e.enSuelo = false; e.rapidez = 2.2f; } else e.rapidez = 5.6f;
        pasar(s, e, 3.0f);
        return s.energia;
    };
    CHECK(tras(true) == doctest::Approx(tras(false)).epsilon(0.01));
}

TEST_CASE("Barras: la lava, el fuego y la temperatura extrema quitan vida") {
    Entradas lava; lava.enLava = true;
    Estado a; pasar(a, lava, 2.0f);
    CHECK(a.vida == doctest::Approx(50.0f).epsilon(0.02));
    CHECK(a.ultimaCausa == Causa::LAVA);

    Entradas fuego; fuego.fuego = 1.0f;
    Estado b; pasar(b, fuego, 5.0f);
    CHECK(b.vida == doctest::Approx(80.0f).epsilon(0.02));
    Entradas lejos; lejos.fuego = 0.3f;                    // el horno a unos pasos no quema
    Estado c; pasar(c, lejos, 5.0f);
    CHECK(c.vida == 100.0f);

    Entradas frio; frio.temperatura = -5.0f;
    Estado f; pasar(f, frio, 10.0f);
    CHECK(f.vida == doctest::Approx(85.0f).epsilon(0.02));
    CHECK(f.ultimaCausa == Causa::FRIO);
    Entradas fresco; fresco.temperatura = -3.0f;
    Estado g; pasar(g, fresco, 10.0f);
    CHECK(g.vida == 100.0f);
    Entradas calor; calor.temperatura = 5.0f;
    Estado h; pasar(h, calor, 10.0f);
    CHECK(h.ultimaCausa == Causa::CALOR);
}

TEST_CASE("Barras: correr y saltar gastan energia; a cero se agota y no puede correr") {
    Estado s;
    Entradas corre;
    corre.corriendo = true; corre.rapidez = 5.6f;
    pasar(s, corre, 5.0f);                                 // (con resistencia 0: el gasto de siempre)
    CHECK(s.energia == doctest::Approx(45.0f).epsilon(0.02));
    s.saltar();
    CHECK(s.energia == doctest::Approx(40.0f).epsilon(0.02));
    CHECK(s.puedeCorrer());
    pasar(s, corre, 12.0f);
    CHECK(s.energia == 0.0f);
    CHECK_FALSE(s.puedeCorrer());
    // Recupera un poco: sigue agotado hasta llegar a 20. (La recarga va por
    // cada 100 de maximo: con 80, 9 x 0,8 por segundo.)
    Entradas quieto;
    pasar(s, quieto, 1.0f);
    CHECK(s.energia == doctest::Approx(7.2f).epsilon(0.03));
    CHECK_FALSE(s.puedeCorrer());
    pasar(s, quieto, 2.0f);
    CHECK(s.puedeCorrer());
    // Saltar sin energia no la deja negativa.
    Estado v; v.energia = 2.0f;
    v.saltar();
    CHECK(v.energia == 0.0f);
}

TEST_CASE("Barras: se recarga parado, dormido y andando con sigilo; andando normal, no") {
    auto tras = [](const Entradas& e) {
        Estado s;
        s.energia = 10.0f;
        pasar(s, e, 4.0f);
        return s.energia;
    };
    Entradas quieto;
    Entradas dormido; dormido.durmiendo = true;
    Entradas sigilo; sigilo.sigilo = true; sigilo.rapidez = 1.5f;
    Entradas andando; andando.rapidez = 4.3f;
    Entradas saltando; saltando.rapidez = 0.0f; saltando.enSuelo = false;
    CHECK(tras(quieto) == doctest::Approx(10.0f + 36.0f * 0.8f).epsilon(0.02));
    CHECK(tras(dormido) == doctest::Approx(10.0f + 64.0f * 0.8f).epsilon(0.02));
    CHECK(tras(sigilo) == doctest::Approx(10.0f + 20.0f * 0.8f).epsilon(0.02));
    CHECK(tras(andando) == doctest::Approx(10.0f));
    CHECK(tras(saltando) == doctest::Approx(10.0f));       // en el aire no descansa
    CHECK(tras(dormido) > tras(quieto));
    CHECK(tras(quieto) > tras(sigilo));
    // Golpear gasta, aunque este parado.
    Entradas picando; picando.golpeando = true;
    CHECK(tras(picando) < 10.0f);
    // Nadar (el doble toque de W en agua honda) gasta.
    Entradas nada; nada.nadando = true; nada.corriendo = true; nada.rapidez = 2.0f;
    CHECK(tras(nada) == 0.0f);
}

TEST_CASE("Barras: en creativo no baja nada") {
    Estado s;
    s.vida = 40.0f; s.energia = 0.0f; s.agotado = true;
    Entradas e;
    e.creativo = true; e.enLava = true; e.bajoAgua = true; e.corriendo = true; e.rapidez = 6.0f;
    pasar(s, e, 30.0f);
    CHECK(s.vida == 100.0f);
    CHECK(s.energia == s.energiaMax());
    CHECK(s.puedeCorrer());
    // Ni entrena ni se desentrena: el tiempo pasa y la resistencia no cambia.
    Estado r; r.empezar(30.0f);
    e.dias = 0.05f;
    for (int i = 0; i < 1200; ++i) r.avanzar(0.25f, e);   // 300 s corriendo (1800 bloques) y 60 dias
    CHECK(r.resistencia == 30.0f);
    CHECK(r.entreno.sinEjercicio == 0.0f);
}

// ---- LA RESISTENCIA SE ENTRENA (ver "LA RESISTENCIA SE ENTRENA" en Barras.h) ----

TEST_CASE("Barras: la resistencia empieza en 0 y no sube sin ejercicio") {
    Estado s;
    Entradas corre; corre.corriendo = true; corre.rapidez = 5.6f; corre.golpeando = true;
    pasar(s, corre, 30.0f);                                // 168 bloques: todavia no llega a 1000
    s.danar(20.0f, Causa::ANIMAL);
    s.saltar();
    CHECK(s.resistencia == 0.0f);
    Entradas anda; anda.rapidez = 4.3f;                    // andar no entrena
    Estado t;
    pasar(t, anda, 600.0f);
    Entradas picando; picando.golpeando = true;            // ni picar
    pasar(t, picando, 600.0f);
    CHECK(t.resistencia == 0.0f);
}

TEST_CASE("Barras: 20 saltos seguidos dan +3 de resistencia; espaciados, no") {
    // PEDIDO: "si saltas repetidamente, como 20 veces, ganas 3 de resistencia".
    Estado s;
    Entradas quieto;
    for (int i = 0; i < 19; ++i) { s.saltar(); pasar(s, quieto, 1.0f); }
    CHECK(s.resistencia == 0.0f);
    s.saltar();
    CHECK(s.resistencia == doctest::Approx(3.0f));
    for (int i = 0; i < 20; ++i) { s.saltar(); pasar(s, quieto, 1.0f); }
    CHECK(s.resistencia == doctest::Approx(6.0f));         // y otros 20, otros 3
    // Con mas de 4 s entre salto y salto la racha se corta.
    Estado t;
    for (int i = 0; i < 40; ++i) { t.saltar(); pasar(t, quieto, 5.0f); }
    CHECK(t.resistencia == 0.0f);
}

TEST_CASE("Barras: 1000 bloques corriendo dan +10; 400 nadando, +5") {
    // PEDIDO: "si corres una distancia de 1000 bloques, ganas 10 de resistencia".
    Estado s;
    Entradas corre; corre.corriendo = true; corre.rapidez = 5.6f;
    pasar(s, corre, 170.0f);                               // 952 bloques
    CHECK(s.resistencia == 0.0f);
    Entradas quieto;
    pasar(s, quieto, 30.0f);                               // parar no borra lo corrido
    pasar(s, corre, 10.0f);                                // 1008
    CHECK(s.resistencia == doctest::Approx(10.0f));
    CHECK(s.entreno.corrido == doctest::Approx(8.0f).epsilon(0.05));
    // Nadando.
    Estado n;
    Entradas chapotea; chapotea.nadando = true; chapotea.rapidez = 1.1f;
    pasar(n, chapotea, 400.0f);                            // chapotear no entrena
    CHECK(n.resistencia == 0.0f);
    Entradas nada = chapotea; nada.corriendo = true; nada.rapidez = 2.2f;
    pasar(n, nada, 185.0f);                                // 407 bloques
    CHECK(n.resistencia == doctest::Approx(5.0f));
    // Y nunca pasa de 100.
    Estado m; m.empezar(99.0f);
    pasar(m, corre, 180.0f);
    CHECK(m.resistencia == 100.0f);
}

TEST_CASE("Barras: mas resistencia, mas energia maxima y un gasto que baja exponencialmente") {
    CHECK(energiaMaxima(0.0f) == doctest::Approx(80.0f));
    CHECK(energiaMaxima(100.0f) == doctest::Approx(150.0f));
    CHECK(energiaMaxima(RESISTENCIA_MUNDO_VIEJO) == doctest::Approx(100.0f));   // el maximo de antes
    CHECK(factorGasto(0.0f, 0.0f) == doctest::Approx(1.0f));
    CHECK(factorGasto(100.0f, 0.0f) == doctest::Approx(0.449f).epsilon(0.01));
    // Exponencial: cada 25 puntos multiplican el gasto por lo mismo.
    const float k = factorGasto(25.0f, 0.0f) / factorGasto(0.0f, 0.0f);
    CHECK(factorGasto(50.0f, 0.0f) / factorGasto(25.0f, 0.0f) == doctest::Approx(k));
    CHECK(factorGasto(100.0f, 0.0f) / factorGasto(75.0f, 0.0f) == doctest::Approx(k));
    // Lo que aguanta corriendo hasta agotarse.
    auto aguanta = [](float resistencia) {
        Estado s; s.empezar(resistencia);
        Entradas corre; corre.corriendo = true; corre.rapidez = 5.6f;
        float t = 0.0f;
        while (s.puedeCorrer() && t < 300.0f) { s.avanzar(1.0f / 60.0f, corre); t += 1.0f / 60.0f; }
        return t;
    };
    const float a0 = aguanta(0.0f), a50 = aguanta(50.0f), a100 = aguanta(100.0f);
    CHECK(a0 == doctest::Approx(80.0f / 7.0f).epsilon(0.02));     // algo menos que los 14 s de antes
    CHECK(a50 > a0 * 1.8f);
    CHECK(a100 > a0 * 4.0f);
    // Y los saltos: con resistencia se puede saltar mas veces seguidas.
    auto saltos = [](float resistencia) {
        Estado s; s.empezar(resistencia);
        int n = 0;
        while (s.puedeCorrer() && n < 1000) { s.saltar(); ++n; }
        return n;
    };
    CHECK(saltos(100.0f) > saltos(0.0f) * 3);
}

TEST_CASE("Barras: flotar quieto recarga; nadar (doble toque) gasta; chapotear, ni lo uno ni lo otro") {
    // PEDIDO: "al quedarce quieto y flotar en el agua, recarga energia".
    auto tras = [](const Entradas& e) {
        Estado s;
        s.energia = 40.0f;
        pasar(s, e, 4.0f);
        return s.energia;
    };
    Entradas flota; flota.nadando = true; flota.enSuelo = false;
    Entradas buceaQuieto = flota; buceaQuieto.bajoAgua = true;
    Entradas chapotea = flota; chapotea.rapidez = 1.1f;
    Entradas nada = flota; nada.corriendo = true; nada.rapidez = 2.2f;
    CHECK(tras(flota) == doctest::Approx(40.0f + 4.0f * RECARGA_FLOTANDO * 0.8f).epsilon(0.02));
    CHECK(tras(buceaQuieto) == doctest::Approx(40.0f));    // aguantando la respiracion, ni gasta ni recarga
    CHECK(tras(chapotea) == doctest::Approx(40.0f));
    CHECK(tras(nada) == doctest::Approx(40.0f - 4.0f * GASTO_NADAR).epsilon(0.02));
    // Flotar recarga menos que estar parado en tierra.
    Entradas quieto;
    CHECK(tras(flota) < tras(quieto));
}

TEST_CASE("Barras: sin ejercicio 3-6 dias pierde resistencia, y el maximo de energia con ella") {
    // PEDIDO: "si el jugador no hace actividad fisica, pierde un poco de
    // resistencia si no hace en 3-6 dia/noche y la energia poco a poco perdera
    // su maximo".
    auto dias = [](Estado& s, float n, const Entradas& e) {
        Entradas d = e;
        for (int i = 0; i < (int)(n * 100.0f + 0.5f); ++i) { d.dias = 0.01f; s.avanzar(0.25f, d); }
    };
    Estado s; s.empezar(50.0f);
    Entradas quieto;
    dias(s, 3.0f, quieto);
    CHECK(s.resistencia == doctest::Approx(50.0f));        // tres dias de gracia
    CHECK(s.energia == doctest::Approx(energiaMaxima(50.0f)));
    dias(s, 3.0f, quieto);
    CHECK(s.resistencia < 50.0f);                          // del 3 al 6 empieza a perder...
    CHECK(s.resistencia > 46.0f);                          // ...poco (3 en esos tres dias)
    dias(s, 4.0f, quieto);
    CHECK(s.resistencia == doctest::Approx(50.0f - 3.0f - 8.0f).epsilon(0.02));   // ...y luego 2 por dia
    CHECK(s.energiaMax() < energiaMaxima(50.0f));
    CHECK(s.energia == doctest::Approx(s.energiaMax()));   // la energia no pasa del maximo nuevo
    // Volver a entrenar descuenta los dias: 30 s de ejercicio, un dia.
    const float antes = s.entreno.sinEjercicio;
    Entradas corre; corre.corriendo = true; corre.rapidez = 5.6f;
    pasar(s, corre, 60.0f);
    CHECK(s.entreno.sinEjercicio == doctest::Approx(antes - 2.0f).epsilon(0.02));
    // Nunca baja de 0.
    Estado t;
    dias(t, 20.0f, quieto);
    CHECK(t.resistencia == 0.0f);
    CHECK(t.energiaMax() == doctest::Approx(80.0f));
}

TEST_CASE("Barras: cuanto mas tarda en hacer ejercicio, mas rapido se cansa (acotado)") {
    // PEDIDO: "y que cuando tarde en hacer ejercicio, se canse mas rapido".
    CHECK(factorGasto(40.0f, 2.0f) > factorGasto(40.0f, 0.0f));
    CHECK(factorGasto(40.0f, 5.0f) > factorGasto(40.0f, 2.0f));
    CHECK(factorGasto(40.0f, 7.0f) == doctest::Approx(factorGasto(40.0f, 0.0f) * 1.35f));
    CHECK(factorGasto(40.0f, 60.0f) == doctest::Approx(factorGasto(40.0f, 7.0f)));   // tope: +35 %
    // Corriendo, tras una semana parado, la energia baja un 35 % mas deprisa.
    Estado fresco; fresco.empezar(40.0f);
    Estado parado; parado.empezar(40.0f); parado.entreno.sinEjercicio = 7.0f;
    Entradas corre; corre.corriendo = true; corre.rapidez = 5.6f;
    pasar(fresco, corre, 2.0f);
    pasar(parado, corre, 2.0f);
    const float g0 = energiaMaxima(40.0f) - fresco.energia, g1 = energiaMaxima(40.0f) - parado.energia;
    CHECK(g1 == doctest::Approx(g0 * 1.35f).epsilon(0.03));
    // Y se va al volver a entrenar.
    pasar(parado, corre, 7.0f * 30.0f);
    CHECK(parado.entreno.sinEjercicio == doctest::Approx(0.0f));
    CHECK(parado.gasto() == doctest::Approx(factorGasto(parado.resistencia, 0.0f)));
}

TEST_CASE("Barras: desmayarse no borra lo entrenado; lo entrenado se guarda y se lee") {
    Estado s; s.empezar(42.0f);
    s.entreno.corrido = 321.0f;
    s.entreno.sinEjercicio = 2.5f;
    s.danar(500.0f, Causa::LAVA);
    REQUIRE(s.sinVida());
    s.reponer();
    CHECK(s.vida == 100.0f);
    CHECK(s.resistencia == doctest::Approx(42.0f));
    CHECK(s.energia == doctest::Approx(energiaMaxima(42.0f)));
    CHECK(s.entreno.corrido == doctest::Approx(321.0f));
    // Ida y vuelta por texto.
    Estado l;
    l.leer(s.texto());
    CHECK(l.resistencia == doctest::Approx(42.0f));
    CHECK(l.entreno.corrido == doctest::Approx(321.0f));
    CHECK(l.entreno.sinEjercicio == doctest::Approx(2.5f));
    // Lo que no se entiende se ignora; lo fuera de rango se acota.
    Estado b;
    b.leer("basura\nresistencia=abc\nnadado=99999\n=3\n");
    CHECK(b.resistencia == 0.0f);
    CHECK(b.entreno.nadado == doctest::Approx(BLOQUES_NADAR));
    Estado c;
    c.leer("resistencia=250\n");
    CHECK(c.resistencia == 100.0f);
}
