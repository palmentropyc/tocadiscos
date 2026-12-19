// Lector PN532 simulado a nivel de trama SPI (#6) y reglas de la web (#5).
#include <unity.h>
#include <cstring>
#include "../dobles.h"
#include "nucleo/sha256.h"
#include "nucleo/web.h"
using namespace td;

void setUp() {}
void tearDown() {}

// PN532 que entiende las tramas reales: estado (0x02), lectura (0x03), escritura (0x01).
struct Pn532Falso : BusSpi {
  std::vector<uint8_t> uid;  // vacío = sin tarjeta
  bool vivo = true;
  int corromper = 0, mudo = 0;
  bool alterna = false;  // como el PN532 real: una búsqueda sí y otra no con la tarjeta apoyada
  int busquedas = 0;  // próximas respuestas con suma errónea / sin listo
  std::deque<std::vector<uint8_t>> salida;
  std::vector<uint8_t> escrito;
  bool cs = false;
  RelojFalso* reloj = nullptr;
  int ordenes = 0;
  void seleccionar(bool a) override {
    if (cs && !a) procesar();
    cs = a;
    if (a) escrito.clear();
  }
  void escribir(const uint8_t* d, size_t n) override { escrito.insert(escrito.end(), d, d + n); }
  void leer(uint8_t* d, size_t n) override {
    memset(d, 0, n);
    if (escrito.size() == 1 && escrito[0] == 0x02) { d[0] = (!salida.empty() && !mudo) ? 1 : 0; if (mudo) mudo--; return; }
    if (escrito.size() == 1 && escrito[0] == 0x03 && !salida.empty()) {
      auto v = salida.front(); salida.pop_front();
      memcpy(d, v.data(), std::min(n, v.size()));
    }
  }
  void esperarUs(uint32_t) override {}
  void dormirMs(uint32_t m) override { if (reloj) reloj->t += m; }
  void procesar() {
    if (escrito.size() < 9 || escrito[0] != 0x01 || !vivo) return;
    uint8_t len = escrito[4], cod = escrito[7];
    ordenes++;
    salida.push_back({0, 0, 0xff, 0, 0xff, 0});
    std::vector<uint8_t> datos;
    if (cod == 0x02) datos = {0x32, 0x01, 0x06, 0x07};
    else if (cod == 0x4a) {
      if (uid.empty() || (alterna && busquedas++ % 2)) datos = {0};
      else { datos = {1, 1, 0, 0x44, 0, (uint8_t)uid.size()}; datos.insert(datos.end(), uid.begin(), uid.end()); }
    }
    (void)len;
    std::vector<uint8_t> r = {0, 0, 0xff, (uint8_t)(datos.size() + 2), 0, 0xd5, (uint8_t)(cod + 1)};
    r[4] = (uint8_t)(-(int)r[3]);
    r.insert(r.end(), datos.begin(), datos.end());
    uint8_t s = 0;
    for (size_t i = 5; i < r.size(); i++) s += r[i];
    r.push_back((uint8_t)(-s + (corromper ? 1 : 0)));
    if (corromper) corromper--;
    r.push_back(0);
    salida.push_back(r);
  }
};

void uid_4_7_10() {
  Pn532Falso f;
  Pn532 p(f);
  TEST_ASSERT_TRUE(p.iniciar());
  std::string u;
  TEST_ASSERT_EQUAL(Lectura::Nada, p.leer(u));
  f.uid = {0x04, 0xa1, 0xb2, 0xc3};
  TEST_ASSERT_EQUAL(Lectura::Tarjeta, p.leer(u));
  TEST_ASSERT_EQUAL_STRING("04A1B2C3", u.c_str());
  f.uid = {4, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  p.leer(u);
  TEST_ASSERT_EQUAL_STRING("04112233445566", u.c_str());
  f.uid = {0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13};
  p.leer(u);
  TEST_ASSERT_EQUAL_STRING("0A0B0C0D0E0F10111213", u.c_str());
  f.uid = {1, 2, 3, 4, 5};  // longitud imposible
  TEST_ASSERT_EQUAL(Lectura::Error, p.leer(u));
  f.corromper = 1;
  f.uid = {1, 2, 3, 4};
  TEST_ASSERT_EQUAL(Lectura::Error, p.leer(u));  // suma incorrecta
  f.salida.clear();
  TEST_ASSERT_EQUAL(Lectura::Tarjeta, p.leer(u));
}

void sin_lector() {
  Pn532Falso f;
  f.vivo = false;
  Pn532 p(f);
  TEST_ASSERT_FALSE(p.iniciar());
}

void sondeo_retiradas_y_fallos() {
  RelojFalso r;
  Pn532Falso f;
  f.reloj = &r;
  Pn532 p(f);
  Sondeo s(p, r);
  TEST_ASSERT_TRUE(s.iniciar());
  auto pasar = [&](uint32_t ms, std::vector<Sondeo::Cambio>& c) { for (uint32_t t = 0; t < ms; t += 50) { r.t += 50; auto x = s.paso(); if (x.hay) c.push_back(x); } };
  std::vector<Sondeo::Cambio> c;
  f.uid = {4, 0xa1, 0xb2, 0xc3};
  pasar(1000, c);
  TEST_ASSERT_EQUAL(1, (int)c.size());  // una tarjeta mantenida: un solo evento
  TEST_ASSERT_EQUAL_STRING("04A1B2C3", c[0].uid.c_str());
  f.corromper = 3;  // fallos sueltos: no son una retirada
  pasar(1000, c);
  TEST_ASSERT_EQUAL(1, (int)c.size());
  f.alterna = true;  // lecturas vacías sueltas con la tarjeta apoyada: no son una retirada
  pasar(2000, c);
  TEST_ASSERT_EQUAL(1, (int)c.size());
  f.alterna = false;
  f.uid.clear();
  pasar(200, c);
  TEST_ASSERT_EQUAL(1, (int)c.size());  // aún no: hacen falta 3 vacías seguidas
  pasar(600, c);
  TEST_ASSERT_EQUAL(2, (int)c.size());
  TEST_ASSERT_EQUAL_STRING("", c[1].uid.c_str());
  f.uid = {4, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};  // dos tarjetas seguidas
  pasar(400, c);
  f.uid = {4, 0xa1, 0xb2, 0xc3};
  pasar(400, c);  // cambio directo de una a otra: sin esperar
  TEST_ASSERT_EQUAL(4, (int)c.size());
  // el lector deja de responder: tras 6 fallos se desactiva y se reintenta con espera creciente
  f.vivo = false;
  f.salida.clear();
  pasar(3000, c);
  TEST_ASSERT_FALSE(s.disponible());
  uint32_t antes = s.reinicios();
  pasar(10000, c);
  TEST_ASSERT_GREATER_THAN(antes, s.reinicios());
  TEST_ASSERT_LESS_THAN(antes + 6, s.reinicios());  // 1, 2, 4, 8 s…
  f.vivo = true;
  f.salida.clear();
  pasar(70000, c);
  TEST_ASSERT_TRUE(s.disponible());  // se recupera sin reiniciar la placa
}

// ---- Web ----
struct ServiciosFalsos : Servicios {
  bool learn = false, reader = true;
  std::vector<AudioInfo> lista{{"cuento", 750759, 125126, 22050, 1, true, ""}, {"roto", 5000, 0, 0, 0, false, "No es un MP3 válido"}};
  uint32_t libre = 900000;
  Coleccion guardada;
  std::vector<std::string> borrados;
  Resultado res{Res::Sonando, ""};
  std::string ip() override { return "192.168.1.50"; }
  bool lector() override { return reader; }
  std::string ultimoUid() override { return "04A1B2C3"; }
  void aprender(bool a) override { learn = a; }
  bool aprendiendo() override { return learn; }
  bool dispositivos(std::vector<std::string>& n, std::string&) override { n = {"Echo Dot Salón"}; return true; }
  bool actual(Actual& a, std::string& e) override { e = "Pon una canción en Spotify y vuelve a intentarlo."; return false; }
  Resultado alternar(const Tarjeta&) override { return res; }
  std::vector<AudioInfo> audios() override { return lista; }
  uint32_t espacioLibre() override { return libre; }
  bool borrarAudio(const std::string& id, std::string&) override { borrados.push_back(id); return true; }
  std::string estadoBt() override { return "{\"estado\":\"libre\"}"; }
  bool explorarBt(bool, std::string&) override { return true; }
  bool elegirBt(size_t i, std::string& e) override { if (i > 0) { e = "Vuelve a buscar altavoces"; return false; } return true; }
  void olvidarBt() override {}
  std::string diagnostico() override { return "{}"; }
  void coleccionGuardada(const Coleccion& c) override { guardada = c; }
  int cambios_lugar = 0;
  std::string archivo_acceso;
  bool accesoSpotify(const std::string& c, const std::string& a, std::string& url, std::string&) override {
    archivo_acceso = a;
    url = "https://accounts.spotify.com/authorize?client_id=" + c;
    return true;
  }
  bool terminarSpotify(const std::string& u, std::string& e) override {
    if (u.find("code=") == std::string::npos) { e = "Pega la dirección completa"; return false; }
    return true;
  }
  void lugarCambiado() override { cambios_lugar++; }
};

struct Sitio {
  RelojFalso reloj;
  AlmacenFalso almacen;
  ServiciosFalsos s;
  Acceso acceso{almacen, reloj};
  Web web{acceso, almacen, s};
  std::string clave = std::string(47, 'a') + "1";
  Peticion pet(const std::string& ruta, const std::string& cuerpo = "{}") {
    Peticion p;
    p.metodo = "POST";
    p.ruta = ruta;
    p.cuerpo = cuerpo;
    p.cabeceras = {{"host", "tocadiscos.local"}, {"origin", "http://tocadiscos.local"}, {"content-type", "application/json"}, {"x-mando", clave}};
    return p;
  }
  void vincular() { web.atender(pet("/pair")); web.boton(); }
};

void pagina_y_host() {
  Sitio w;
  Peticion p;
  p.metodo = "GET"; p.ruta = "/"; p.cabeceras["host"] = "tocadiscos.local";
  TEST_ASSERT_TRUE(w.web.atender(p).pagina);
  p.cabeceras["host"] = "192.168.1.50:80";
  TEST_ASSERT_TRUE(w.web.atender(p).pagina);
  p.cabeceras["host"] = "evil.example";  // rebinding de DNS
  TEST_ASSERT_EQUAL(403, w.web.atender(p).codigo);
  Peticion q = w.pet("/info");
  q.cabeceras["origin"] = "http://evil.example";
  TEST_ASSERT_EQUAL(404, w.web.atender(q).codigo);
  q = w.pet("/info");
  q.cabeceras["content-type"] = "text/plain";  // formulario de otra web
  TEST_ASSERT_EQUAL(404, w.web.atender(q).codigo);
}

void vinculacion_con_boot() {
  Sitio w;
  TEST_ASSERT_EQUAL(403, w.web.atender(w.pet("/info")).codigo);
  Peticion sin = w.pet("/pair");
  sin.cabeceras.erase("x-mando");
  TEST_ASSERT_EQUAL(403, w.web.atender(sin).codigo);
  TEST_ASSERT_EQUAL_STRING("{\"ok\":false}", w.web.atender(w.pet("/pair")).json.c_str());
  TEST_ASSERT_TRUE(w.web.boton());  // BOOT 3 s confirma
  TEST_ASSERT_FALSE(w.web.boton());
  TEST_ASSERT_EQUAL_STRING("{\"ok\":true}", w.web.atender(w.pet("/status")).json.c_str());
  TEST_ASSERT_EQUAL(200, w.web.atender(w.pet("/info")).codigo);
  TEST_ASSERT_EQUAL(200, w.web.atender(w.pet("/forget")).codigo);
  TEST_ASSERT_EQUAL(403, w.web.atender(w.pet("/info")).codigo);
}

void guardar_con_revision() {
  Sitio w;
  w.vincular();
  Respuesta r = w.web.atender(w.pet("/info"));
  JsonDocument d;
  deserializeJson(d, r.json);
  std::string rev = d["rev"];
  TEST_ASSERT_EQUAL_STRING("Echo Dot Salón", d["data"]["echo"]);
  TEST_ASSERT_EQUAL(2, d["data"]["v"].as<int>());
  std::string nueva = R"({"rev":")" + rev + R"(","data":{"v":2,"echo":"Echo Dot Salón","cards":[{"src":"local","id":"cuento","title":"Cuento","uid":"04A1B2C3"}]}})";
  w.s.learn = true;
  r = w.web.atender(w.pet("/save", nueva));
  TEST_ASSERT_EQUAL_MESSAGE(200, r.codigo, r.json.c_str());
  TEST_ASSERT_FALSE(w.s.learn);  // guardar detiene el aprendizaje
  TEST_ASSERT_EQUAL(1, w.s.guardada.cards.size());
  r = w.web.atender(w.pet("/save", nueva));  // revisión vieja
  TEST_ASSERT_EQUAL(400, r.codigo);
  TEST_ASSERT_NOT_NULL(strstr(r.json.c_str(), "Recarga"));
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/save", "{no json")).codigo);
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/save", R"({"rev":"x","data":{"echo":"","cards":[]}})")).codigo);
  TEST_ASSERT_EQUAL(413, w.web.atender(w.pet("/save", std::string(19000, ' '))).codigo);
  // copia v1 exportada por la web antigua: se importa tal cual
  deserializeJson(d, w.web.atender(w.pet("/info")).json);
  rev = d["rev"].as<std::string>();
  r = w.web.atender(w.pet("/save", R"({"rev":")" + rev + R"(","data":{"echo":"Echo Dot Salón","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":"Doble Vida","artist":"Joaquín Sabina","uid":""}]}})"));
  TEST_ASSERT_EQUAL_MESSAGE(200, r.codigo, r.json.c_str());
  TEST_ASSERT_EQUAL_STRING("spotify", w.s.guardada.cards[0].src.c_str());
}

void aprender_y_rutas() {
  Sitio w;
  w.vincular();
  Respuesta r = w.web.atender(w.pet("/scan", R"({"start":true})"));
  TEST_ASSERT_EQUAL_STRING(R"({"reader":true,"uid":"04A1B2C3","learning":true})", r.json.c_str());
  w.web.atender(w.pet("/scan", R"({"stop":true})"));
  TEST_ASSERT_FALSE(w.s.learn);
  TEST_ASSERT_EQUAL_STRING(R"({"devices":["Echo Dot Salón"]})", w.web.atender(w.pet("/devices")).json.c_str());
  r = w.web.atender(w.pet("/current"));
  TEST_ASSERT_EQUAL(400, r.codigo);
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/toggle", R"({"id":"desconocida"})")).codigo);
  r = w.web.atender(w.pet("/toggle", R"({"id":"2ARuQCjfOMW878sfb6yYty"})"));  // src por defecto: spotify
  TEST_ASSERT_EQUAL_STRING(R"({"playing":true})", r.json.c_str());
  w.s.res = {Res::Bloqueada, ""};
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/toggle", R"({"id":"2ARuQCjfOMW878sfb6yYty"})")).codigo);
  w.s.res = {Res::Error, "Audio no encontrado"};
  TEST_ASSERT_EQUAL(503, w.web.atender(w.pet("/toggle", R"({"id":"2ARuQCjfOMW878sfb6yYty"})")).codigo);
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/nada")).codigo);
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/bt", R"({"action":"choose","index":3})")).codigo);
}

void audios_y_subidas() {
  Sitio w;
  w.vincular();
  w.almacen.f["cards.json"] = R"({"v":2,"echo":"E","cards":[{"src":"local","id":"cuento","title":"C"},{"src":"local","id":"perdido","title":"P"}]})";
  Respuesta r = w.web.atender(w.pet("/audios"));
  JsonDocument d;
  deserializeJson(d, r.json);
  TEST_ASSERT_EQUAL(2, d["audios"].size());
  TEST_ASSERT_EQUAL(125126, d["audios"][0]["ms"].as<int>());
  TEST_ASSERT_FALSE(d["audios"][1]["ok"].as<bool>());
  TEST_ASSERT_EQUAL_STRING("perdido", d["missing"][0]);  // ficha sin archivo
  TEST_ASSERT_EQUAL(900000, d["free"].as<int>());
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/audio/delete", R"({"id":"cuento"})")).codigo);  // en uso
  TEST_ASSERT_EQUAL(200, w.web.atender(w.pet("/audio/delete", R"({"id":"roto"})")).codigo);
  TEST_ASSERT_EQUAL(400, w.web.atender(w.pet("/audio/delete", R"({"id":"../auth"})")).codigo);
  // subidas
  auto subir = [&](const std::string& ruta, const char* tipo, const char* largo) {
    Peticion p = w.pet(ruta);
    p.cabeceras["content-type"] = tipo;
    p.cabeceras["content-length"] = largo;
    std::string id;
    Respuesta e;
    bool ok = w.web.permitirSubida(p, id, e);
    return ok ? 200 : e.codigo;
  };
  TEST_ASSERT_EQUAL(200, subir("/upload?id=nana", "multipart/form-data; boundary=x", "400000"));
  TEST_ASSERT_EQUAL(415, subir("/upload?id=nana", "text/plain", "400000"));
  TEST_ASSERT_EQUAL(400, subir("/upload?id=../wifi", "multipart/form-data; boundary=x", "400000"));
  TEST_ASSERT_EQUAL(400, subir("/upload?id=Nana", "multipart/form-data; boundary=x", "400000"));
  TEST_ASSERT_EQUAL(411, subir("/upload?id=nana", "multipart/form-data; boundary=x", "0"));
  TEST_ASSERT_EQUAL(413, subir("/upload?id=nana", "multipart/form-data; boundary=x", "7000000"));
  TEST_ASSERT_EQUAL(507, subir("/upload?id=nana", "multipart/form-data; boundary=x", "890000"));
  w.web.atender(w.pet("/forget"));
  TEST_ASSERT_EQUAL(403, subir("/upload?id=nana", "multipart/form-data; boundary=x", "400000"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(uid_4_7_10);
  RUN_TEST(sin_lector);
  RUN_TEST(sondeo_retiradas_y_fallos);
  RUN_TEST(pagina_y_host);
  RUN_TEST(vinculacion_con_boot);
  RUN_TEST(guardar_con_revision);
  RUN_TEST(aprender_y_rutas);
  RUN_TEST(audios_y_subidas);
  return UNITY_END();
}
