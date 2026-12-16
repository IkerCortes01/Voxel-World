#ifndef PLAYER_TYPES_H
#define PLAYER_TYPES_H

#include <cmath>
#include <cstdint>

// ============================================================================
// PLAYER TYPES - Tipos y configuracion compartidos del sistema de movimiento
// ============================================================================
// Este header no depende de NADA del motor (ni OpenGL, ni World, ni GLFW).
// Contiene:
//   - MoveVec3: vector matematico independiente
//   - MovementConfig: TODOS los parametros ajustables en un solo sitio
//   - MovementState: estado del jugador (datos puros)
//   - IWorldQuery: interfaz de consulta al mundo (inversion de dependencias)
//
// PRINCIPIO SOLID aplicado: Dependency Inversion.
// Los modulos de fisica dependen de la ABSTRACCION IWorldQuery, no de la
// clase World concreta. Esto permite:
//   - Probar la fisica sin cargar un mundo real (tests deterministas)
//   - Cambiar el backend del mundo sin tocar la fisica
// ============================================================================

namespace PlayerSys {

// ----------------------------------------------------------------------------
// VECTOR 3D
// ----------------------------------------------------------------------------
// Propio, para que el modulo no dependa del Vec3 del motor.
struct MoveVec3 {
    float x, y, z;

    MoveVec3() : x(0), y(0), z(0) {}
    MoveVec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    MoveVec3 operator+(const MoveVec3& o) const { return MoveVec3(x+o.x, y+o.y, z+o.z); }
    MoveVec3 operator-(const MoveVec3& o) const { return MoveVec3(x-o.x, y-o.y, z-o.z); }
    MoveVec3 operator*(float s)           const { return MoveVec3(x*s, y*s, z*s); }

    MoveVec3& operator+=(const MoveVec3& o) { x+=o.x; y+=o.y; z+=o.z; return *this; }

    float lengthSq()   const { return x*x + y*y + z*z; }
    float length()     const { return sqrtf(lengthSq()); }
    float lengthSqXZ() const { return x*x + z*z; }
    float lengthXZ()   const { return sqrtf(lengthSqXZ()); }

    MoveVec3 normalized() const {
        const float len = length();
        if (len < 1e-6f) return MoveVec3(0,0,0);
        const float inv = 1.0f / len;
        return MoveVec3(x*inv, y*inv, z*inv);
    }

    // Normaliza solo el plano horizontal, conservando Y.
    MoveVec3 normalizedXZ() const {
        const float len = lengthXZ();
        if (len < 1e-6f) return MoveVec3(0, y, 0);
        const float inv = 1.0f / len;
        return MoveVec3(x*inv, y, z*inv);
    }

    bool isFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

// ----------------------------------------------------------------------------
// CONFIGURACION DE MOVIMIENTO
// ----------------------------------------------------------------------------
// TODOS los numeros magicos del sistema viven aqui. Ajustar la sensacion del
// personaje = tocar esta struct, sin buscar constantes por el codigo.
//
// Los valores por defecto reproducen la sensacion de un sandbox voxel
// moderno: respuesta inmediata, inercia corta pero perceptible, salto de
// ~1.25 bloques que permite subir un bloque con margen.
struct MovementConfig {

    // ---- DIMENSIONES DE LA CAPSULA ----
    float width        = 0.6f;   // Anchura (diametro de la capsula)
    float height       = 1.8f;   // Altura de pie
    // Agachado: 0.95, no 1.5.
    //
    // El caso de uso principal de agacharse en un sandbox voxel es PASAR POR
    // UN HUECO DE 1 BLOQUE (excavar un tunel de una altura). Con 1.5 la caja
    // seguia sin caber en un hueco de 1.0 y agacharse no servia para nada
    // salvo caminar despacio. Con 0.95 cabe con margen.
    float crouchHeight = 0.95f;  // Altura agachado
    float eyeHeight    = 1.62f;  // Altura de camara de pie
    // 0.86 y no 0.80: con 0.80 el ojo quedaba a la altura del cuello y los
    // hombros de la figura agachada, y se veian atravesados. Sigue por debajo
    // del techo de la caja (0.95), asi que no se ve a traves de un techo.
    float crouchEyeHeight = 0.86f; // Altura de camara agachado
    // Tumbado boca abajo (SHIFT dos veces): el torso en el suelo, la cabeza
    // levantada mirando al frente.
    float proneHeight    = 0.55f;
    float proneEyeHeight = 0.42f;
    // Medio agachado inspeccionando: la caja no cambia (sigue cabiendo donde
    // cabe de pie), solo baja la vista.
    float inspeccionEyeHeight = 1.30f;
    // Lo rapido que la camara sube o baja al cambiar de postura (1/s). Un
    // cuerpo que se agacha no teletransporta la cabeza.
    float postureEyeRate = 9.0f;

    // ---- VELOCIDADES OBJETIVO (bloques/segundo) ----
    float walkSpeed    = 4.317f; // Caminar
    float sprintSpeed  = 5.612f; // Correr (~1.3x)
    float crouchSpeed  = 1.31f;  // Agachado
    float proneSpeed   = 0.75f;  // Tumbado: se arrastra
    float sigiloSpeed  = 1.90f;  // CTRL una vez y W: andar despacio
    float inspeccionSpeed = 1.15f; // ...y SHIFT: medio agachado, inspeccionando
    float swimSpeed    = 2.20f;  // Nadando (doble toque de W en agua honda)
    float paddleSpeed  = 1.15f;  // En agua honda sin nadar: chapotea, a flote
    float flySpeed     = 10.0f;  // Vuelo creativo
    float flySprintSpeed = 21.0f;// Vuelo rapido
    float ladderSpeed  = 2.35f;  // Subir/bajar escalera

    // ---- ACELERACION Y FRICCION ----
    // Modelo exponencial: v += (objetivo - v) * (1 - exp(-tasa*dt))
    // Es INDEPENDIENTE DEL FPS por construccion (ver MovementSystem).
    float groundAccel    = 45.0f; // Respuesta en suelo (alto = inmediato)
    float groundFriction = 38.0f; // Frenado en suelo
    float airAccel       = 9.0f;  // Control aereo parcial
    float airFriction    = 1.2f;  // Rozamiento del aire (bajo = conserva impulso)
    float waterAccel     = 12.0f;
    float waterFriction  = 6.0f;

    // ---- SALTO ----
    // La altura es el parametro AUTORITATIVO; la velocidad inicial se deriva
    // de ella y de la gravedad (ver JumpSystem). Asi "quiero saltar 1.25
    // bloques" se expresa directamente.
    float jumpHeight       = 1.252f; // Bloques de altura del salto
    float sprintJumpBoost  = 0.20f;  // Impulso horizontal extra al saltar corriendo
    float coyoteTime       = 0.10f;  // Margen para saltar tras dejar el borde (s)
    float jumpBufferTime   = 0.12f;  // Margen para registrar salto antes de aterrizar (s)
    float waterJumpSpeed   = 3.2f;   // Impulso de nado hacia arriba

    // ---- GRAVEDAD ----
    float gravity          = 28.0f;  // Bloques/s^2 (suave)
    float fallGravityMult  = 1.28f;  // Gravedad extra al caer -> respuesta mas nitida
    float maxFallSpeed     = 78.4f;  // Velocidad terminal
    float waterGravity     = 4.5f;   // Gravedad reducida en agua
    float buoyancy         = 3.6f;   // (ya no se usa: el empuje sale de la inmersion)

    // ---- EL AGUA, COMO AGUA ----
    // PEDIDO: "mejora el agua, para que ya no sea un bloque como tal y se
    // comporte mas como agua de la realidad".
    // Para el jugador el agua era un interruptor: tocar UNA casilla con agua
    // -- aunque fuese un charco de dos pixeles -- lo ponia a nadar. Ahora lo
    // que cuenta es CUANTA agua le cubre (la inmersion, de 0 a 1):
    //   - poca: vadea. Anda por el fondo, mas despacio cuanto mas le cubre,
    //     y salta menos.
    //   - le pasa del pecho: nada.
    //   - y flota por Arquimedes: el empuje crece con lo sumergido y se
    //     iguala al peso cuando el agua le llega a la linea de flotacion, asi
    //     que quieto se queda con la cabeza fuera, meciendose con las olas.
    // La corriente del agua lo arrastra, mas cuanto mas hundido va.
    float swimEnter        = 0.60f;  // inmersion a partir de la cual nada...
    float swimExit         = 0.45f;  // ...y por debajo de la cual vuelve a hacer pie
    float floatLine        = 0.90f;  // inmersion a la que flota en equilibrio
    float wadeDrag         = 0.55f;  // lo que pierde de velocidad al vadear con el agua al pecho
    float wadeJumpLoss     = 0.45f;  // lo que pierde de salto, igual
    float wadeMin          = 0.08f;  // menos inmersion que esto no se nota (un charco)
    float currentPush      = 0.85f;  // cuanta de la velocidad de la corriente se lleva el cuerpo

    // ---- ⭐ NADAR Y SUMERGIRSE ----
    // PEDIDO: "has nuevas funciones al jugador, que seran nadar,sumerguirse
    // etc, al meterse a nadar en el agua, pero solo se activara cuando este el
    // jugador en agua de 2 bloques minimo, no 1".
    // PEDIDO: "cambia que para nadar tienes presionar 2 veces W como correr y
    // empieza a nadar".
    //   - Se esta en el agua (flota, chapotea, bucea) solo si la columna de
    //     agua donde esta tiene 2 bloques o casi (1,75: una de 2 con la de
    //     arriba sin llenar del todo). Con menos, aunque le cubra agachado o
    //     tumbado, hace pie y vadea.
    //   - En ella, sin mas, chapotea: a flote y despacio (paddleSpeed). El
    //     doble toque de W (el mismo que hace correr en tierra: cmd.sprint)
    //     lo pone a NADAR, a swimSpeed; soltar W o salir de lo hondo lo acaba.
    //   - SHIFT lo hunde y el salto lo sube, como siempre. Ya debajo, al
    //     avanzar va hacia donde mira (bucear libre); mirando al frente
    //     mantiene la profundidad.
    //   - Contra la orilla, saltando, se impulsa para salir (waterExitSpeed).
    float swimDepth        = 1.75f;  // bloques de agua para empezar a estar en el agua...
    float swimDepthExit    = 1.60f;  // ...y por debajo de los que se vuelve a hacer pie
    float waterExitSpeed   = 7.0f;   // impulso al saltar contra la orilla (bloques/s)
    float diveMinPitch     = 8.0f;   // grados: mirando casi al frente, bucea recto

    // ---- ESCALONES ----
    // Era 1.05, para subir bloques completos andando. Ya no: los bloques
    // completos se saltan, como se pidio, y solo se sube andando lo que es
    // un escalon de verdad (los niveles parciales).
    // PEDIDO: "elimina la mecanica de cuando tocas un bloque mas alto del
    // suelo subes al instante". 0.85 sube cualquier nivel (el mas alto, el 7,
    // mide 13/16 = 0.81) pero NO un bloque completo: ese hay que saltarlo.
    float stepHeight       = 0.85f;  // Altura maxima a subir automaticamente
    float maxStepUpSpeed   = 0.0f;   // 0 = instantaneo (sin animacion vertical)

    // ---- COLISIONES ----
    float skinWidth        = 0.001f; // Margen anti-penetracion
    int   maxSlideIterations = 3;    // Iteraciones de deslizamiento por eje

    // ---- CAMARA ----
    float mouseSensitivity = 0.15f;
    bool  invertY          = false;
    float maxPitch         = 89.9f;
    float stepSmoothTime   = 0.10f;  // Suavizado visual al subir escalon (s)
    bool  enableCameraSmoothing = true;

    // ---- FIXED TIMESTEP ----
    // La fisica se integra en pasos fijos, lo que garantiza resultados
    // identicos a cualquier FPS (ver PhysicsSystem).
    float fixedTimeStep    = 1.0f / 120.0f; // 120 Hz
    // 16 pasos = 0.133 s de tiempo simulado por frame, suficiente para
    // absorber el clamp de dt del motor (0.1 s = 12 pasos) sin perder tiempo.
    //
    // Con el valor anterior (8) el tope era 0.0667 s: por debajo de ~15 FPS la
    // fisica no podia consumir todo el tiempo real y el juego entraba en
    // CAMARA LENTA permanente (a 10 FPS el mundo avanzaba al 66% de
    // velocidad). Se midio: ratio tiempo simulado/real = 0.667 a 10 FPS.
    // Justo el escenario "equipo lento" que hay que proteger.
    int   maxSubSteps      = 16;            // Tope anti espiral de la muerte
};

// ----------------------------------------------------------------------------
// ESTADO DEL JUGADOR
// ----------------------------------------------------------------------------
// Datos puros. Ningun metodo con logica: los sistemas operan sobre este
// estado (Single Responsibility).
struct MovementState {
    MoveVec3 position;
    MoveVec3 velocity;

    // Orientacion
    float yaw   = 0.0f;   // grados
    float pitch = 0.0f;   // grados

    // --- Flags de contacto ---
    bool onGround      = false;
    bool wasOnGround   = false;
    bool hitCeiling    = false;
    bool hitWall       = false;

    // --- Estados de movimiento ---
    bool isSprinting   = false;
    bool sinEnergia    = false;  // agotado (ver player/Barras.h): no puede correr; lo pone el motor
    bool isCrouching   = false;
    bool isProne       = false;  // tumbado; implica isCrouching
    bool isSigilo      = false;  // andando despacio (ver Postura.h)
    bool isInspeccion  = false;  // medio agachado; implica isSigilo
    bool isFlying      = false;
    bool isInWater     = false;  // en el agua honda (2 bloques): flota, chapotea, nada o bucea
    bool isSwimming    = false;  // nadando de verdad: doble toque de W en agua honda
    float profundidad  = 0.0f;   // bloques de agua de la columna donde esta (0 si no la hay)
    bool vadeando      = false;  // con agua, pero haciendo pie
    float inmersion    = 0.0f;   // que parte del cuerpo esta bajo el agua (0..1)
    float corrienteX   = 0.0f;   // la corriente del agua donde esta (bloques/s)
    float corrienteZ   = 0.0f;
    bool isSubmerged   = false;  // ojos bajo el agua
    bool isOnLadder    = false;

    // --- Temporizadores (para coyote time y buffer de salto) ---
    float timeSinceGrounded = 999.0f;
    float timeSinceJumpPressed = 999.0f;
    bool  jumpConsumed = false;

    // --- Datos de colision (depuracion) ---
    MoveVec3 lastCollisionNormal;
    MoveVec3 lastMoveDirection;
    int      collisionChecksThisFrame = 0;

    // --- Suavizado visual del escalon ---
    // Al subir un escalon la posicion salta instantaneamente, pero la CAMARA
    // se interpola para que no haya un tiron vertical.
    float stepSmoothOffset = 0.0f;

    // --- La altura del ojo, que va hacia la de la postura sin saltos ---
    // < 0: aun sin fijar (toma la de la postura al primer frame).
    float alturaOjo = -1.0f;

    // --- Interpolacion de render ---
    // Guarda la posicion del paso fisico anterior para interpolar el render
    // entre pasos fijos (elimina el micro-stutter).
    MoveVec3 previousPosition;
};

// ----------------------------------------------------------------------------
// COMANDO DE ENTRADA
// ----------------------------------------------------------------------------
// El input se traduce a esta estructura NEUTRA antes de llegar a la fisica.
// Ventaja: la fisica no sabe nada de GLFW ni de teclas concretas, y se puede
// alimentar desde un test, una repeticion o la red.
struct InputCommand {
    float moveForward = 0.0f; // [-1, 1]
    float moveRight   = 0.0f; // [-1, 1]
    bool  jump        = false;
    bool  sprint      = false;
    bool  crouch      = false;
    bool  prone       = false;  // tumbado (ver Postura.h)
    bool  sigilo      = false;
    bool  inspeccion  = false;
    bool  flyUp       = false;
    bool  flyDown     = false;

    // Delta del raton acumulado este frame (grados ya escalados).
    float lookDeltaYaw   = 0.0f;
    float lookDeltaPitch = 0.0f;

    void clear() {
        moveForward = moveRight = 0.0f;
        jump = sprint = crouch = prone = sigilo = inspeccion = flyUp = flyDown = false;
        lookDeltaYaw = lookDeltaPitch = 0.0f;
    }
};

// ----------------------------------------------------------------------------
// INTERFAZ DE CONSULTA AL MUNDO (Dependency Inversion)
// ----------------------------------------------------------------------------
// Lo MINIMO que la fisica necesita saber del mundo. El motor implementa esto
// sobre su clase World; los tests lo implementan sobre un mundo sintetico.
class IWorldQuery {
public:
    virtual ~IWorldQuery() = default;

    // Un bloque solido bloquea el movimiento.
    virtual bool isSolid(int x, int y, int z) const = 0;
    // Agua: afecta a flotabilidad y velocidad.
    virtual bool isLiquid(int x, int y, int z) const = 0;
    // Escalera: permite ascenso vertical controlado.
    virtual bool isClimbable(int x, int y, int z) const = 0;

    // ⭐ EL AGUA NO ES UN BLOQUE: TIENE NIVEL Y CORRE.
    // Hasta donde llena el liquido esa casilla (0 = no hay, 1 = entera; puede
    // pasar de 1 o quedarse corto si hay oleaje). Por defecto, lo de antes:
    // la casilla entera.
    virtual float liquidLevel(int x, int y, int z) const {
        return isLiquid(x, y, z) ? 1.0f : 0.0f;
    }
    // La corriente del liquido de esa casilla, en bloques/s. false = quieto.
    virtual bool liquidFlow(int, int, int, float& vx, float& vz) const {
        vx = vz = 0.0f;
        return false;
    }

    // ------------------------------------------------------------------------
    // HITBOX POR BLOQUE
    // ------------------------------------------------------------------------
    // Casi todos los bloques ocupan su voxel entero, pero algunos no: el
    // cladodio del nopal es una losa de 5/16 de grosor, y chocar contra un
    // cubo completo donde solo hay una penca fina se siente mal.
    //
    // Devuelve false si el bloque no colisiona; si devuelve true, rellena la
    // caja en COORDENADAS LOCALES del voxel (0..1 en cada eje). La
    // implementacion por defecto es el cubo completo, asi que un motor que no
    // necesite formas propias no tiene que tocar nada.
    virtual bool getBlockBox(int x, int y, int z,
                             float& minX, float& minY, float& minZ,
                             float& maxX, float& maxY, float& maxZ) const {
        if (!isSolid(x, y, z)) return false;
        minX = 0.0f; minY = 0.0f; minZ = 0.0f;
        maxX = 1.0f; maxY = 1.0f; maxZ = 1.0f;
        return true;
    }

    // ⭐ TODAS LAS CAJAS DE UN BLOQUE, NO SOLO UNA.
    //
    // PEDIDO: "arregla que donde un bloque modificado tenga vacio, no contara
    // como bloque completo y el jugador puede pasar libre".
    //
    // getBlockBox da UNA caja por casilla, asi que una escalera, una pared con
    // puerta o una columna -- que son varias cajas con hueco entre ellas --
    // chocaban como el cubo entero. Esta devuelve cada caja por separado
    // (x0, y0, z0, x1, y1, z1 en coordenadas de la casilla): se choca con lo
    // que hay y se pasa por donde no hay nada. Devuelve cuantas ha escrito
    // (0 = no frena). Por defecto, la unica caja de getBlockBox.
    static constexpr int MAX_CAJAS_POR_BLOQUE = 40;
    virtual int getBlockBoxes(int x, int y, int z, float cajas[][6], int maximo) const {
        if (maximo < 1) return 0;
        if (!getBlockBox(x, y, z, cajas[0][0], cajas[0][1], cajas[0][2],
                                  cajas[0][3], cajas[0][4], cajas[0][5])) return 0;
        return 1;
    }
};

// ----------------------------------------------------------------------------
// UTILIDADES MATEMATICAS
// ----------------------------------------------------------------------------
namespace MathUtil {

    inline float clamp(float v, float lo, float hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }

    inline float lerp(float a, float b, float t) {
        return a + (b - a) * t;
    }

    // ------------------------------------------------------------------------
    // SUAVIZADO INDEPENDIENTE DEL FRAMERATE
    // ------------------------------------------------------------------------
    // El lerp ingenuo `v += (objetivo - v) * tasa * dt` DEPENDE del framerate:
    // a 30 FPS converge distinto que a 240 FPS, porque aplicar N veces un
    // factor no equivale a aplicarlo una vez con N*dt.
    //
    // La forma correcta es la solucion exacta de la EDO dv/dt = k(objetivo-v):
    //     v(t+dt) = objetivo + (v - objetivo) * exp(-k*dt)
    //
    // Esto SI es exacto a cualquier dt, y es lo que hace que el movimiento se
    // sienta identico a 30 y a 500 FPS.
    inline float damp(float current, float target, float rate, float dt) {
        if (rate <= 0.0f) return current;
        const float t = 1.0f - expf(-rate * dt);
        return current + (target - current) * t;
    }

    inline float sign(float v) {
        return (v > 0.0f) ? 1.0f : ((v < 0.0f) ? -1.0f : 0.0f);
    }

    constexpr float PI = 3.14159265358979323846f;
    constexpr float DEG2RAD = PI / 180.0f;

} // namespace MathUtil

} // namespace PlayerSys

#endif // PLAYER_TYPES_H
