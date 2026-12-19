// Cliente de Spotify y coordinación de fuentes (#4) con un Spotify simulado,
// una fuente local simulada y un ejecutor que permite peticiones lentas.
#include <unity.h>
#include "../dobles.h"
using namespace td;

void setUp() {}
void tearDown() {}

static const char* COL = R"({"v":2,"echo":"Echo Dot Salón","cards":[
 {"src":"spotify","id":"2ARuQCjfOMW878sfb6yYty","title":"Doble Vida","uid":"04A1B2C3"},
 {"src":"spotify","id":"4uLU6hMCjMI75M1A2tKUQC","title":"Otra","uid":"04D5E6F7"},
 {"src":"local","id":"cuento","title":"Cuento","uid":"04112233445566"},
 {"src":"local","id":"nana","title":"Nana","uid":"0A0B0C0D0E0F10111213"},
 {"src":"spotify","tipo":"playlist","id":"37i9dQZF1DXcBWIGoYBM5M","title":"Nanas","uid":"04CAFE01"}]})";
static const std::string LISTA = "spotify:playlist:37i9dQZF1DXcBWIGoYBM5M", SEGUNDA = "spotify:track:segundadelalista000000";
static const std::string DOBLE = "spotify:track:2ARuQCjfOMW878sfb6yYty", OTRA = "spotify:track:4uLU6hMCjMI75M1A2tKUQC";

struct Mundo {
  RelojFalso reloj;
  AlmacenFalso almacen;
  SpotifySimulado sim;
  Spotify sp{sim, almacen, reloj};
  EjecutorManual ej;
  LocalFalsa local;
  AvisosFalsos avisos;
  Coordinador c{ej, local, avisos, reloj};
  Mundo(bool inmediato = true) {
    almacen.f["auth.json"] = R"(["cliente","refresco"])";
    ej.sp = &sp;
    ej.inmediato = inmediato;
    ej.vigente = [this](uint32_t g) { return c.vigente(g); };
    Coleccion col;
    std::string e;
    desdeJson(COL, col, e);
    c.coleccion(col);
  }
  void pasar(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) { reloj.t += 100; c.paso(); }
  }
  void poner(const char* uid) { c.tarjeta(uid); c.paso(); }
  void quitar() { c.retirada(); c.paso(); }
};

// ---- Spotify ----
void token_y_rotacion() {
  Mundo m;
  m.sim.rotar = true;
  Resultado r = m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón");
  TEST_ASSERT_EQUAL(Res::Sonando, r.r);
  std::string a;
  m.almacen.leer("auth.json", a);
  TEST_ASSERT_EQUAL_STRING(R"(["cliente","rotado1"])", a.c_str());  // se guarda el refresco nuevo
  m.sim.caducar = true;  // 401: renueva y repite
  r = m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón");
  TEST_ASSERT_EQUAL(Res::Pausado, r.r);
  TEST_ASSERT_EQUAL(2, m.sim.token_n);
}

void destino_ausente_ambiguo_restringido() {
  Mundo m;
  TEST_ASSERT_EQUAL(Res::Error, m.sp.accion(DOBLE, Modo::Alternar, "Echo Cocina").r);
  m.sim.devices.push_back({"echo2", "Echo Dot Salón"});
  Resultado r = m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón");
  TEST_ASSERT_EQUAL(Res::Error, r.r);
  TEST_ASSERT_EQUAL_STRING("Destino ausente, ambiguo o restringido", r.motivo.c_str());
  m.sim.devices.pop_back();
  m.sim.devices[0].restricted = true;
  TEST_ASSERT_EQUAL(Res::Error, m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL(0, m.sim.puts());  // nunca usa otro altavoz
}

void la_tarjeta_manda() {
  Mundo m;
  // Pausar no toca música ajena
  m.sim.device = "movil"; m.sim.uri = OTRA; m.sim.playing = true;
  TEST_ASSERT_EQUAL(Res::Nada, m.sp.accion(DOBLE, Modo::Pausar, "Echo Dot Salón").r);
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL(0, m.sim.puts());
  // Liberar solo mira el propio altavoz: música en el móvil no bloquea un cuento
  TEST_ASSERT_EQUAL(Res::Nada, m.sp.accion(DOBLE, Modo::Liberar, "Echo Dot Salón").r);
  // Reproducir sustituye lo que suene en la cuenta y dice cuánto falta
  Resultado r = m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón");
  TEST_ASSERT_EQUAL(Res::Sonando, r.r);
  TEST_ASSERT_EQUAL_STRING("echo1", m.sim.device.c_str());
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_EQUAL(0, m.sim.progress);
  TEST_ASSERT_EQUAL(200000, r.restante_ms);
  // Música ajena en el propio altavoz: Liberar la pausa para el audio local
  m.sim.uri = OTRA;
  TEST_ASSERT_EQUAL(Res::Pausado, m.sp.accion(DOBLE, Modo::Liberar, "Echo Dot Salón").r);
  TEST_ASSERT_FALSE(m.sim.playing);
  m.sim.playing = true;
  m.sim.uri = DOBLE;
  TEST_ASSERT_EQUAL(Res::Pausado, m.sp.accion(DOBLE, Modo::Liberar, "Echo Dot Salón").r);
  TEST_ASSERT_FALSE(m.sim.playing);
}

void reanuda_en_su_posicion() {
  Mundo m;
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón").r);
  m.sim.progress = 61234;
  TEST_ASSERT_EQUAL(Res::Pausado, m.sp.accion(DOBLE, Modo::Pausar, "Echo Dot Salón").r);
  m.sim.progress = 0;
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL(61234, m.sim.progress);  // donde la pausó la placa
  TEST_ASSERT_EQUAL_STRING("PUT /v1/me/player/play?device_id=echo1", m.sim.log[0].c_str());  // sin preguntar antes
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón").r);  // ya suena: sin orden
  TEST_ASSERT_EQUAL(0, m.sim.puts());
  // Otra canción sonando en el altavoz: se sustituye
  m.sim.uri = OTRA;
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_EQUAL(1, m.sim.puts());
}

// Una tarjeta solo paga el play: token y Echo se preparan en reposo.
void echo_recordado_y_token_al_dia() {
  Mundo m;
  m.sp.mantener("Echo Dot Salón");
  TEST_ASSERT_EQUAL(2, (int)m.sim.log.size());  // POST token y GET devices
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Reanudar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL_STRING("PUT /v1/me/player/play?device_id=echo1", m.sim.log[0].c_str());
  m.sp.mantener("Echo Dot Salón");  // todo al día: nada
  TEST_ASSERT_EQUAL(2, (int)m.sim.log.size());
  // El Echo cambia de identificador: 404, se busca otra vez y se repite
  m.sim.devices[0].id = "echo2";
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(OTRA, Modo::Iniciar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL_STRING("echo2", m.sim.device.c_str());
  TEST_ASSERT_EQUAL_STRING("GET /v1/me/player/devices", m.sim.log[1].c_str());
  // Cerca de caducar, mantener renueva el token antes de que haga falta
  m.reloj.t += 56 * 60 * 1000;
  m.sp.mantener("Echo Dot Salón");
  TEST_ASSERT_EQUAL(2, m.sim.token_n);
  m.reloj.t += 60 * 60 * 1000;  // sin mantener: se renueva antes de pedir, sin 401
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, m.sp.accion(DOBLE, Modo::Iniciar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL_STRING("POST /api/token", m.sim.log[0].c_str());
  TEST_ASSERT_EQUAL(3, m.sim.token_n);
}

void sin_red_sin_confirmar_y_cancelada() {
  Mundo m;
  m.sim.red = false;
  Resultado r = m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón");
  TEST_ASSERT_EQUAL(Res::Error, r.r);
  TEST_ASSERT_EQUAL_STRING("Sin conexión con Spotify", r.motivo.c_str());
  m.sim.red = true;
  m.sim.ignorar_play = true;
  uint32_t t0 = m.reloj.t;
  TEST_ASSERT_EQUAL(Res::SinConfirmar, m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón").r);
  TEST_ASSERT_EQUAL(2700, m.reloj.t - t0);  // tres comprobaciones de 900 ms, sin reintentar
  TEST_ASSERT_EQUAL(1, m.sim.puts());
  TEST_ASSERT_EQUAL(Res::Cancelada, m.sp.accion(DOBLE, Modo::Alternar, "Echo Dot Salón", 0, [] { return false; }).r);
  TEST_ASSERT_EQUAL(1, m.sim.puts());  // cancelada antes de enviar
}

void dispositivos_y_actual() {
  Mundo m;
  std::vector<std::string> n;
  std::string e;
  m.sim.devices.push_back({"x", "Restringido", true});
  TEST_ASSERT_TRUE(m.sp.dispositivos(n, e));
  TEST_ASSERT_EQUAL(2, n.size());
  Actual a;
  TEST_ASSERT_FALSE(m.sp.actual(a, e));
  TEST_ASSERT_EQUAL_STRING("Pon una canción en Spotify y vuelve a intentarlo.", e.c_str());
  m.sim.device = "echo1"; m.sim.uri = DOBLE; m.sim.playing = true;
  TEST_ASSERT_TRUE(m.sp.actual(a, e));
  TEST_ASSERT_EQUAL_STRING("2ARuQCjfOMW878sfb6yYty", a.id.c_str());
  TEST_ASSERT_EQUAL_STRING("A, B", a.artist.c_str());
}

// ---- Coordinación ----
void tarjeta_spotify_mantener_y_retirar() {
  Mundo m;
  m.poner("04A1B2C3");
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_TRUE(m.c.activa());
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Aceptada));
  int puts = m.sim.puts();
  m.pasar(5000);
  m.c.tarjeta("04A1B2C3");  // el lector la vuelve a ver: no repite
  m.c.paso();
  TEST_ASSERT_EQUAL(puts, m.sim.puts());
  m.quitar();
  m.pasar(1500);
  TEST_ASSERT_TRUE(m.sim.playing);  // retirada breve: sigue
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL(puts, m.sim.puts());
  m.quitar();
  m.pasar(2100);
  TEST_ASSERT_FALSE(m.sim.playing);  // 2 s sin tarjeta: pausa
  TEST_ASSERT_FALSE(m.c.activa());
  m.poner("04A1B2C3");  // vuelve: reanuda en su posición
  TEST_ASSERT_TRUE(m.sim.playing);
}

void spotify_cuento_spotify() {
  Mundo m;
  m.poner("04A1B2C3");
  m.pasar(10000);
  m.quitar();
  m.pasar(2500);
  TEST_ASSERT_FALSE(m.sim.playing);
  m.poner("04112233445566");  // cuento: pausa lo propio (ya pausado) y arranca local
  TEST_ASSERT_EQUAL(1, (int)m.local.log.size());
  TEST_ASSERT_EQUAL_STRING("iniciar cuento", m.local.log[0].c_str());
  m.local.e = EstadoLocal::Sonando;
  m.c.paso();
  TEST_ASSERT_TRUE(m.c.activa());
  TEST_ASSERT_EQUAL(Fuente::Local, m.c.fuente());
  m.local.e = EstadoLocal::Terminado;  // fin natural
  m.c.paso();
  TEST_ASSERT_EQUAL_STRING("parar", m.local.log.back().c_str());  // libera Bluetooth
  TEST_ASSERT_FALSE(m.c.activa());
  m.c.tarjeta("04112233445566");  // sigue puesta: no repite
  TEST_ASSERT_EQUAL(2, (int)m.local.log.size());
  // vuelve a Spotify: el Echo tarda en reaparecer en la lista
  m.pasar(10000);
  m.quitar();
  m.pasar(2500);
  auto lista = m.sim.devices;
  m.sim.devices.clear();
  int vueltas = 0;
  m.sim.antes_put = nullptr;
  m.reloj.t += 0;
  SpotifySimulado* s = &m.sim;
  // reaparece al segundo intento
  struct Reaparece : Reloj { RelojFalso& r; SpotifySimulado& s; std::vector<SpotifySimulado::Disp> l; int& n;
    Reaparece(RelojFalso& a, SpotifySimulado& b, std::vector<SpotifySimulado::Disp> c, int& d) : r(a), s(b), l(c), n(d) {}
    uint32_t ms() override { return r.ms(); } void dormir(uint32_t d) override { r.dormir(d); if (++n == 1) s.devices = l; } };
  Reaparece rr(m.reloj, *s, lista, vueltas);
  Spotify sp2(m.sim, m.almacen, rr);
  m.ej.sp = &sp2;
  m.poner("04D5E6F7");
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING(OTRA.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_GREATER_OR_EQUAL(1, vueltas);
}

void cuento_mientras_suena_spotify_propio() {
  Mundo m;
  m.poner("04A1B2C3");
  m.pasar(10000);
  m.quitar();
  m.pasar(1000);  // sin llegar a pausar
  m.pasar(1000);
  m.poner("04112233445566");
  m.c.paso();
  TEST_ASSERT_FALSE(m.sim.playing);  // pausada la sesión propia antes del Bluetooth
  TEST_ASSERT_EQUAL_STRING("iniciar cuento", m.local.log.back().c_str());
}

static void modo(Mundo& m, const char* al_retirar) {
  Coleccion col;
  std::string e;
  desdeJson(COL, col, e);
  col.al_retirar = al_retirar;
  m.c.coleccion(col);
}

void entera_sigue_al_quitar() {
  Mundo m;
  modo(m, "entera");
  m.sim.duration = 60000;
  m.poner("04A1B2C3");
  TEST_ASSERT_TRUE(m.sim.playing);
  m.quitar();
  m.pasar(5000);
  TEST_ASSERT_TRUE(m.sim.playing);  // no se pausa al quitarla
  TEST_ASSERT_TRUE(m.c.activa());
  m.poner("04A1B2C3");  // reponerla no la reinicia
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Aceptada));
  m.quitar();
  m.pasar(15000);
  m.poner("04D5E6F7");  // otra tarjeta sí la cambia
  TEST_ASSERT_EQUAL_STRING(OTRA.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_TRUE(m.sim.playing);
}

void bloqueo_hasta_que_acaba() {
  Mundo m;
  modo(m, "bloqueo");
  m.sim.duration = 60000;
  m.poner("04A1B2C3");
  m.quitar();
  m.pasar(20000);
  m.poner("04D5E6F7");  // suena Doble Vida: se ignora con aviso
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Bloqueada));
  m.quitar();
  m.poner("04112233445566");  // un cuento tampoco
  TEST_ASSERT_TRUE(m.local.log.empty());
  m.quitar();
  m.pasar(45000);  // la pista ha terminado (60 s y margen)
  TEST_ASSERT_FALSE(m.c.activa());
  m.poner("04D5E6F7");
  TEST_ASSERT_EQUAL_STRING(OTRA.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_TRUE(m.sim.playing);
}

void bloqueo_lo_levanta_un_adulto() {
  Mundo m;
  modo(m, "bloqueo");
  m.poner("04112233445566");
  m.local.e = EstadoLocal::Sonando;
  m.c.paso();
  m.quitar();
  m.pasar(15000);
  m.poner("04A1B2C3");
  TEST_ASSERT_FALSE(m.sim.playing);  // el cuento sigue
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Bloqueada));
  m.quitar();
  m.pasar(3000);
  m.c.boton();  // BOOT: pausa el cuento
  m.c.paso();
  TEST_ASSERT_EQUAL(EstadoLocal::Pausado, m.local.e);
  m.pasar(3000);
  m.poner("04A1B2C3");
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
}

// Una lista se comporta como una canción: el bloqueo dura la canción en curso.
void lista_bloquea_como_una_cancion() {
  Mundo m;
  modo(m, "bloqueo");
  m.sim.duration = 60000;
  m.poner("04CAFE01");
  TEST_ASSERT_EQUAL_STRING(LISTA.c_str(), m.sim.context.c_str());
  TEST_ASSERT_TRUE(m.sim.playing);
  m.quitar();
  m.pasar(5000);
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Bloqueada));
  TEST_ASSERT_EQUAL_STRING(LISTA.c_str(), m.sim.context.c_str());
  m.quitar();
  m.pasar(60000);  // acaba la primera canción; la lista sigue
  TEST_ASSERT_TRUE(m.sim.playing);
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_TRUE(m.sim.context.empty());
}

void lista_se_pausa_y_retoma() {
  Mundo m;
  m.sim.duration = 30000;
  m.poner("04CAFE01");
  m.sim.uri = SEGUNDA;
  m.sim.progress = 4000;
  m.pasar(40000);  // ya va por la segunda canción
  m.quitar();
  m.pasar(3000);
  TEST_ASSERT_FALSE(m.sim.playing);  // quitarla pausa la lista aunque la primera acabara
  m.sim.progress = 0;
  m.sim.log.clear();
  m.poner("04CAFE01");
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING(SEGUNDA.c_str(), m.sim.uri.c_str());  // donde iba
  TEST_ASSERT_EQUAL(4000, m.sim.progress);
  TEST_ASSERT_EQUAL_STRING("PUT /v1/me/player/play?device_id=echo1", m.sim.log[0].c_str());
  m.quitar();
  m.pasar(3000);
  m.sim.offset_malo = true;  // la canción ya no está en la lista: desde el principio
  m.poner("04CAFE01");
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING("spotify:track:primeradelalista00000", m.sim.uri.c_str());
  TEST_ASSERT_EQUAL(0, m.avisos.cuenta(Evento::Error));
}

static void boton_modo(Mundo& m, const char* b) {
  Coleccion col;
  std::string e;
  desdeJson(COL, col, e);
  col.boton = b;
  m.c.coleccion(col);
}

static Res pulsar(Mundo& m) {
  uint32_t id = m.c.boton();
  m.c.paso();
  Resultado r;
  if (!id || !m.c.resultado(id, r)) return Res::Nada;
  return r.r;
}

// Botón «seguir»: pausa, reanuda a medias y, acabada, sigue con el artista.
void boton_sigue_con_el_artista() {
  Mundo m;
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));  // nada sonando: una ficha al azar
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_TRUE(m.sim.uri.rfind("spotify:track:", 0) == 0);
  m.sim.progress = 50000;
  TEST_ASSERT_EQUAL(Res::Pausado, pulsar(m));
  TEST_ASSERT_FALSE(m.sim.playing);
  std::string antes = m.sim.uri;
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));  // pausada a medias: sigue donde iba
  TEST_ASSERT_EQUAL_STRING(antes.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_EQUAL(50000, m.sim.progress);
  m.sim.playing = false;  // la canción acaba
  m.sim.progress = 0;
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));
  TEST_ASSERT_EQUAL_STRING("spotify:artist:autor1", m.sim.context.c_str());
  TEST_ASSERT_TRUE(m.sim.playing);
  m.sim.uri = OTRA; m.sim.playing = true;  // algo ajeno en el Echo: el botón lo pausa
  TEST_ASSERT_EQUAL(Res::Pausado, pulsar(m));
  TEST_ASSERT_FALSE(m.sim.playing);
}

void boton_azar_alternar_y_nada() {
  Mundo m;
  boton_modo(m, "azar");
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));
  m.sim.playing = false; m.sim.progress = 0;  // acabada: otra ficha, no el artista
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));
  TEST_ASSERT_TRUE(m.sim.context.empty() || m.sim.context == LISTA);
  boton_modo(m, "nada");
  m.sim.log.clear();
  TEST_ASSERT_EQUAL(0, (int)m.c.boton());
  TEST_ASSERT_TRUE(m.sim.log.empty());
  boton_modo(m, "alternar");  // la primera ficha, como antes
  m.sim.playing = false;
  TEST_ASSERT_EQUAL(Res::Sonando, pulsar(m));
  TEST_ASSERT_EQUAL_STRING(DOBLE.c_str(), m.sim.uri.c_str());
}

void cuento_con_sesion_ajena_en_el_echo() {
  Mundo m;
  m.sim.device = "echo1"; m.sim.uri = OTRA; m.sim.playing = true;
  m.poner("04112233445566");
  TEST_ASSERT_FALSE(m.sim.playing);  // la tarjeta manda: pausa lo ajeno y suelta el Echo
  TEST_ASSERT_EQUAL_STRING("iniciar cuento", m.local.log.back().c_str());
  TEST_ASSERT_EQUAL(0, m.avisos.cuenta(Evento::Bloqueada));
}

void cuento_sin_wifi() {
  Mundo m;
  m.sim.red = false;
  m.poner("04112233445566");
  TEST_ASSERT_EQUAL_STRING("iniciar cuento", m.local.log.back().c_str());  // lo local no depende de Internet
}

void cambio_rapido_y_desconocida() {
  Mundo m;
  m.poner("04A1B2C3");
  m.quitar();
  m.pasar(1000);
  m.poner("04D5E6F7");  // cambio en 1 s: suena la otra sin pausar antes
  TEST_ASSERT_EQUAL(0, m.avisos.cuenta(Evento::Bloqueada));
  TEST_ASSERT_EQUAL_STRING(OTRA.c_str(), m.sim.uri.c_str());
  TEST_ASSERT_TRUE(m.sim.playing);
  TEST_ASSERT_EQUAL(2, m.sim.puts());  // play, play
  m.pasar(5000);
  TEST_ASSERT_TRUE(m.sim.playing);  // la retirada anterior ya no pausa
  m.quitar();
  m.poner("DEADBEEF");
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Desconocida));
}

void retirada_durante_peticion_lenta() {
  Mundo m(false);
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL(1, (int)m.ej.pendientes.size());  // petición en curso
  m.quitar();
  m.pasar(2500);  // se retiró antes de que Spotify respondiera
  while (m.ej.completar()) m.c.paso();
  TEST_ASSERT_FALSE(m.sim.playing);
  TEST_ASSERT_EQUAL(0, m.sim.puts());  // la orden vieja no llegó a enviarse
  TEST_ASSERT_FALSE(m.c.activa());
}

void respuesta_tardia_no_deja_sonando() {
  Mundo m(false);
  m.poner("04A1B2C3");
  // la orden de play sale y, mientras Spotify confirma, el niño retira la tarjeta
  m.sim.antes_put = [&m] { m.sim.antes_put = nullptr; m.c.retirada(); m.reloj.t += 2500; m.c.paso(); };
  while (m.ej.completar()) m.c.paso();
  m.c.paso();
  while (m.ej.completar()) m.c.paso();
  TEST_ASSERT_FALSE(m.sim.playing);  // se pausa la pista que llegó a sonar
  TEST_ASSERT_FALSE(m.c.activa());
}

void tarjeta_nueva_durante_peticion_lenta() {
  Mundo m(false);
  m.poner("04A1B2C3");
  m.quitar();
  m.pasar(2100);
  m.reloj.t += 9000;
  m.poner("04112233445566");  // primera orden sin terminar: la intención nueva manda
  while (m.ej.completar()) m.c.paso();
  TEST_ASSERT_FALSE(m.sim.playing);
  TEST_ASSERT_EQUAL_STRING("iniciar cuento", m.local.log.back().c_str());
}

void errores_de_spotify() {
  Mundo m;
  m.sim.fallo_play = 500;
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Error));
  TEST_ASSERT_FALSE(m.c.activa());
  m.sim.fallo_play = 0;
  m.sim.red = false;
  m.quitar();
  m.pasar(2500);
  m.poner("04A1B2C3");
  TEST_ASSERT_EQUAL(2, m.avisos.cuenta(Evento::Error));
}

void web_y_boton() {
  Mundo m;
  Coleccion col;
  std::string e;
  desdeJson(COL, col, e);
  uint32_t id = m.c.alternar(col.cards[0]);
  m.c.paso();
  Resultado r;
  TEST_ASSERT_TRUE(m.c.resultado(id, r));
  TEST_ASSERT_EQUAL(Res::Sonando, r.r);
  TEST_ASSERT_FALSE(m.c.activa());  // la web no ata la pista a una tarjeta
  id = m.c.boton();
  m.c.paso();
  TEST_ASSERT_TRUE(m.c.resultado(id, r));
  TEST_ASSERT_EQUAL(Res::Pausado, r.r);
  // local desde la web: alterna pausa y reanudación
  id = m.c.alternar(col.cards[2]);
  m.c.paso();
  m.local.e = EstadoLocal::Sonando;
  m.c.paso();
  TEST_ASSERT_TRUE(m.c.resultado(id, r));
  TEST_ASSERT_EQUAL(Res::Sonando, r.r);
  id = m.c.alternar(col.cards[2]);
  m.c.paso();
  TEST_ASSERT_TRUE(m.c.resultado(id, r));
  TEST_ASSERT_EQUAL(Res::Pausado, r.r);
  TEST_ASSERT_EQUAL_STRING("pausar", m.local.log.back().c_str());
  m.c.alternar(col.cards[2]);
  TEST_ASSERT_EQUAL_STRING("reanudar", m.local.log.back().c_str());
}

void local_falla_y_pausa_larga() {
  Mundo m;
  m.local.fallar = true;
  m.poner("04112233445566");
  TEST_ASSERT_EQUAL(1, m.avisos.cuenta(Evento::Error));
  m.local.fallar = false;
  m.quitar();
  m.pasar(2500);
  m.poner("04112233445566");
  m.local.e = EstadoLocal::Sonando;
  m.c.paso();
  m.quitar();
  m.pasar(2100);
  TEST_ASSERT_EQUAL_STRING("pausar", m.local.log.back().c_str());
  m.pasar(Coordinador::PAUSA_LARGA_MS);
  TEST_ASSERT_EQUAL_STRING("parar", m.local.log.back().c_str());  // suelta el altavoz
}

void retirada_mientras_conecta_bluetooth() {
  Mundo m;
  m.poner("04112233445566");
  TEST_ASSERT_EQUAL(EstadoLocal::Conectando, m.local.e);
  m.quitar();
  m.pasar(2100);
  TEST_ASSERT_EQUAL(EstadoLocal::Pausado, m.local.e);  // no empieza a sonar sin tarjeta
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(token_y_rotacion);
  RUN_TEST(destino_ausente_ambiguo_restringido);
  RUN_TEST(la_tarjeta_manda);
  RUN_TEST(entera_sigue_al_quitar);
  RUN_TEST(bloqueo_hasta_que_acaba);
  RUN_TEST(bloqueo_lo_levanta_un_adulto);
  RUN_TEST(reanuda_en_su_posicion);
  RUN_TEST(echo_recordado_y_token_al_dia);
  RUN_TEST(sin_red_sin_confirmar_y_cancelada);
  RUN_TEST(dispositivos_y_actual);
  RUN_TEST(tarjeta_spotify_mantener_y_retirar);
  RUN_TEST(spotify_cuento_spotify);
  RUN_TEST(cuento_mientras_suena_spotify_propio);
  RUN_TEST(lista_bloquea_como_una_cancion);
  RUN_TEST(lista_se_pausa_y_retoma);
  RUN_TEST(boton_sigue_con_el_artista);
  RUN_TEST(boton_azar_alternar_y_nada);
  RUN_TEST(cuento_con_sesion_ajena_en_el_echo);
  RUN_TEST(cuento_sin_wifi);
  RUN_TEST(cambio_rapido_y_desconocida);
  RUN_TEST(retirada_durante_peticion_lenta);
  RUN_TEST(respuesta_tardia_no_deja_sonando);
  RUN_TEST(tarjeta_nueva_durante_peticion_lenta);
  RUN_TEST(errores_de_spotify);
  RUN_TEST(web_y_boton);
  RUN_TEST(local_falla_y_pausa_larga);
  RUN_TEST(retirada_mientras_conecta_bluetooth);
  return UNITY_END();
}
