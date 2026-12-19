// Lugares (varias casas), acceso a Spotify desde el móvil y altavoz por lugar.
#include <unity.h>
#include "../dobles.h"
#include "nucleo/lugares.h"
#include "nucleo/sha256.h"
#include "nucleo/web.h"
using namespace td;

void setUp() {}
void tearDown() {}

static JsonDocument json(const std::string& s) {
  JsonDocument d;
  deserializeJson(d, s);
  return d;
}

static std::string param(const std::string& url, const std::string& n) {
  size_t i = url.find(n + "=");
  if (i == std::string::npos) return "";
  i += n.size() + 1;
  return url.substr(i, url.find('&', i) - i);
}

// Una placa configurada antes de los lugares: un wifi, una cuenta y un altavoz.
static void configuracionAntigua(AlmacenFalso& a) {
  a.f["wifi.json"] = "[\"MiCasa\",\"clave-de-casa\"]";
  a.f["auth.json"] = "[\"cliente\",\"refresco\"]";
  a.f["bt.json"] = "{\"addr\":\"A1B2C3D4E5F6\",\"name\":\"Echo Dot-ABC\"}";
}

void migra_una_configuracion_antigua() {
  AlmacenFalso a;
  configuracionAntigua(a);
  Lugares l(a);
  l.cargar("Echo Dot Salón");
  Lugar x;
  TEST_ASSERT_TRUE(l.actual(x));
  TEST_ASSERT_EQUAL_STRING("casa", x.id.c_str());
  TEST_ASSERT_EQUAL_STRING("Casa", x.nombre.c_str());
  TEST_ASSERT_EQUAL_STRING("Echo Dot Salón", x.echo.c_str());
  TEST_ASSERT_EQUAL(1, x.redes.size());
  TEST_ASSERT_EQUAL_STRING("MiCasa", x.redes[0].c_str());
  TEST_ASSERT_EQUAL_STRING("[[\"MiCasa\",\"clave-de-casa\"]]", a.f["wifi.json"].c_str());
  TEST_ASSERT_EQUAL_STRING("[\"cliente\",\"refresco\"]", a.f["auth-casa.json"].c_str());
  TEST_ASSERT_TRUE(a.f.count("bt-casa.json"));
  TEST_ASSERT_FALSE(a.f.count("auth.json"));
  TEST_ASSERT_FALSE(a.f.count("bt.json"));
  std::string antes = a.f["lugares.json"];
  Lugares otra(a);  // segundo arranque: nada cambia
  otra.cargar("Otro nombre");
  TEST_ASSERT_EQUAL_STRING(antes.c_str(), a.f["lugares.json"].c_str());
  TEST_ASSERT_TRUE(otra.actual(x));
  TEST_ASSERT_EQUAL_STRING("Echo Dot Salón", x.echo.c_str());
}

void elige_el_lugar_por_el_wifi_visible() {
  AlmacenFalso a;
  configuracionAntigua(a);
  Lugares l(a);
  l.cargar("Echo Dot Salón");
  std::string id, e;
  TEST_ASSERT_TRUE(l.crear("Casa de mamá", id, e));
  TEST_ASSERT_TRUE(l.ponerRed(id, "Mamá", "clave-de-mama", e));
  Red r;
  bool cambio = true;
  TEST_ASSERT_FALSE(l.elegir({"Vecino", "Bar"}, r, cambio));  // ninguna conocida: se queda
  TEST_ASSERT_FALSE(cambio);
  TEST_ASSERT_EQUAL_STRING("casa", l.idActual().c_str());
  TEST_ASSERT_TRUE(l.elegir({"Vecino", "Mamá", "MiCasa"}, r, cambio));  // la más intensa conocida
  TEST_ASSERT_TRUE(cambio);
  TEST_ASSERT_EQUAL_STRING("Mamá", r.ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("clave-de-mama", r.clave.c_str());
  TEST_ASSERT_EQUAL_STRING(id.c_str(), l.idActual().c_str());
  Lugares tras_reinicio(a);  // sin wifi tras reiniciar, sigue en el último lugar
  tras_reinicio.cargar("");
  TEST_ASSERT_EQUAL_STRING(id.c_str(), tras_reinicio.idActual().c_str());
  TEST_ASSERT_TRUE(tras_reinicio.elegir({"MiCasa"}, r, cambio));
  TEST_ASSERT_TRUE(cambio);
  TEST_ASSERT_EQUAL_STRING("casa", tras_reinicio.idActual().c_str());
}

void valida_lugares_y_redes() {
  AlmacenFalso a;
  configuracionAntigua(a);
  Lugares l(a);
  l.cargar("Echo");
  std::string id, e;
  TEST_ASSERT_FALSE(l.crear("", id, e));
  TEST_ASSERT_FALSE(l.crear(std::string(33, 'x'), id, e));
  TEST_ASSERT_TRUE(l.crear("Abuela", id, e));
  TEST_ASSERT_FALSE(l.ponerRed(id, "MiCasa", "clave-de-casa", e));  // ya es de Casa
  TEST_ASSERT_EQUAL_STRING("Ese wifi ya es de Casa", e.c_str());
  TEST_ASSERT_FALSE(l.ponerRed(id, "Abuela", "corta", e));
  TEST_ASSERT_TRUE(l.ponerRed(id, "Abuela", "", e));  // red abierta
  TEST_ASSERT_TRUE(l.ponerRed(id, "Abuela", "otra-clave-1", e));  // cambia la clave
  TEST_ASSERT_EQUAL(2, l.redes().size());
  std::string x;
  TEST_ASSERT_TRUE(l.crear("Tres", x, e));
  TEST_ASSERT_TRUE(l.crear("Cuatro", x, e));
  TEST_ASSERT_FALSE(l.crear("Cinco", x, e));
  TEST_ASSERT_FALSE(l.borrar("casa", e));  // es el actual
  a.f["auth-" + id + ".json"] = "[\"c\",\"r\"]";
  TEST_ASSERT_TRUE(l.borrar(id, e));
  TEST_ASSERT_FALSE(a.f.count("auth-" + id + ".json"));
  TEST_ASSERT_EQUAL(1, l.redes().size());
  TEST_ASSERT_EQUAL(-1, (int)a.f["wifi.json"].find("Abuela"));
  TEST_ASSERT_TRUE(l.quitarRed("casa", "MiCasa", e));
  TEST_ASSERT_TRUE(l.redes().empty());
  // El resumen para la web no lleva claves
  TEST_ASSERT_EQUAL(-1, (int)l.resumen().find("clave"));
}

void lo_suelto_por_usb_va_al_lugar_actual() {
  AlmacenFalso a;
  configuracionAntigua(a);
  Lugares l(a);
  l.cargar("Echo");
  std::string id, e;
  l.crear("Mamá", id, e);
  l.ponerRed(id, "Mamá", "clave-de-mama", e);
  Red r;
  bool cambio;
  l.elegir({"Mamá"}, r, cambio);
  // tocadiscos.py spotify y una red nueva añadida a la lista
  a.f["auth.json"] = "[\"cliente\",\"de-mama\"]";
  a.f["wifi.json"] = "[[\"MiCasa\",\"clave-de-casa\"],[\"Mamá\",\"clave-de-mama\"],[\"Mamá 5G\",\"clave-de-mama\"]]";
  Lugares otra(a);
  otra.cargar("");
  TEST_ASSERT_EQUAL_STRING("[\"cliente\",\"de-mama\"]", a.f["auth-" + id + ".json"].c_str());
  TEST_ASSERT_EQUAL_STRING("[\"cliente\",\"refresco\"]", a.f["auth-casa.json"].c_str());
  Lugar x;
  otra.actual(x);
  TEST_ASSERT_EQUAL(2, x.redes.size());
  TEST_ASSERT_EQUAL_STRING("Mamá 5G", x.redes[1].c_str());
}

void spotify_usa_la_cuenta_del_lugar() {
  RelojFalso reloj;
  AlmacenFalso a;
  SpotifySimulado sim;
  Spotify sp(sim, a, reloj);
  a.f["auth-casa.json"] = "[\"cliente\",\"refresco-casa\"]";
  sp.archivo("auth-casa.json");
  std::vector<std::string> n;
  std::string e;
  TEST_ASSERT_TRUE(sp.dispositivos(n, e));
  sp.archivo("auth-l2.json");  // lugar sin cuenta
  TEST_ASSERT_FALSE(sp.dispositivos(n, e));
  TEST_ASSERT_EQUAL_STRING("Conecta la cuenta de Spotify de este lugar en Ajustes", e.c_str());
  Resultado r = sp.accion("spotify:track:x", Modo::Iniciar, "");  // lugar sin Echo elegido
  TEST_ASSERT_EQUAL(Res::Error, r.r);
  TEST_ASSERT_EQUAL_STRING("Elige en Ajustes el altavoz de Spotify de este lugar", r.motivo.c_str());
}

void acceso_a_spotify_desde_el_movil() {
  RelojFalso reloj;
  AlmacenFalso a;
  SpotifySimulado sim;
  Spotify sp(sim, a, reloj);
  sp.archivo("auth-l2.json");
  // Vector de RFC 7636, apéndice B
  std::string url = sp.iniciarAcceso("0123456789abcdef0123456789abcdef", "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk", "auth-l2.json");
  TEST_ASSERT_EQUAL(0, (int)url.find("https://accounts.spotify.com/authorize?client_id=0123456789abcdef0123456789abcdef&"));
  TEST_ASSERT_EQUAL_STRING("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM", param(url, "code_challenge").c_str());
  TEST_ASSERT_EQUAL_STRING("http%3A%2F%2F127%2E0%2E0%2E1%3A8989%2Flogin", param(url, "redirect_uri").c_str());
  std::string estado = param(url, "state");
  std::string e;
  TEST_ASSERT_FALSE(sp.terminarAcceso("http://127.0.0.1:8989/login?error=access_denied&state=" + estado, e));
  TEST_ASSERT_EQUAL_STRING("Has cancelado el acceso en Spotify", e.c_str());
  TEST_ASSERT_FALSE(sp.terminarAcceso("http://127.0.0.1:8989/login?code=bueno&state=otro", e));
  TEST_ASSERT_FALSE(sp.terminarAcceso("hola", e));
  TEST_ASSERT_TRUE(sp.terminarAcceso("http://127.0.0.1:8989/login?code=bueno&state=" + estado, e));
  TEST_ASSERT_EQUAL_STRING("[\"0123456789abcdef0123456789abcdef\",\"refresco-movil\"]", a.f["auth-l2.json"].c_str());
  std::vector<std::string> n;
  TEST_ASSERT_TRUE(sp.dispositivos(n, e));  // ya puede usar la cuenta
  TEST_ASSERT_FALSE(sp.terminarAcceso("http://127.0.0.1:8989/login?code=bueno&state=" + estado, e));  // un solo uso
  // Caduca a los 15 minutos
  sp.iniciarAcceso("0123456789abcdef0123456789abcdef", std::string(64, 'a'), "auth-l2.json");
  reloj.t += 16 * 60000;
  TEST_ASSERT_FALSE(sp.terminarAcceso("http://127.0.0.1:8989/login?code=bueno&state=" + sha256hex(std::string(64, 'a')).substr(0, 16), e));
  TEST_ASSERT_EQUAL_STRING("Pulsa otra vez Conectar Spotify", e.c_str());
}

void altavoz_por_lugar_sin_borrar_vinculos_ajenos() {
  RelojFalso reloj;
  AlmacenFalso a;
  RadioFalsa radio;
  configuracionAntigua(a);
  Lugares l(a);
  l.cargar("Echo");
  std::string id, e;
  l.crear("Mamá", id, e);
  Enlace en(radio, a, reloj);
  en.compartido = [&](const Direccion& d) { return l.btEnOtroLugar(aHex(d)); };
  en.archivo(Lugares::archivoBt("casa"));
  TEST_ASSERT_TRUE(en.emparejado());
  TEST_ASSERT_EQUAL_STRING("Echo Dot-ABC", en.nombreDestino().c_str());
  // En casa de mamá: sin altavoz, se empareja el suyo
  l.ponerRed(id, "Mamá", "clave-de-mama", e);
  Red r;
  bool cambio;
  l.elegir({"Mamá"}, r, cambio);
  en.archivo(Lugares::archivoBt(id));
  TEST_ASSERT_FALSE(en.emparejado());
  TEST_ASSERT_TRUE(en.explorar());
  Direccion suyo{1, 2, 3, 4, 5, 6};
  en.alEncontrar("Echo Dot-Mamá", suyo, -50);
  TEST_ASSERT_TRUE(en.elegir(0, e));
  TEST_ASSERT_TRUE(a.f.count("bt-" + id + ".json"));
  // Volver a elegir otro altavoz en casa de mamá olvida el suyo, nunca el de casa
  en.liberar();
  TEST_ASSERT_TRUE(en.explorar());
  Direccion casa;
  deHex("A1B2C3D4E5F6", casa);
  en.alEncontrar("Echo Dot-ABC", casa, -70);
  TEST_ASSERT_TRUE(en.elegir(0, e));
  TEST_ASSERT_EQUAL(1, radio.cuenta("olvidar 010203040506"));
  en.olvidar();  // lo usa también casa: se conservan sus claves
  TEST_ASSERT_EQUAL(0, radio.cuenta("olvidar A1B2C3D4E5F6"));
  TEST_ASSERT_TRUE(a.f.count("bt-casa.json"));
}

// ---- Web ----
struct ServiciosLugar : Servicios {
  int cambios = 0;
  std::string archivo;
  std::string ip() override { return "192.168.1.50"; }
  bool lector() override { return true; }
  std::string ultimoUid() override { return ""; }
  void aprender(bool) override {}
  bool aprendiendo() override { return false; }
  bool dispositivos(std::vector<std::string>& n, std::string&) override { n = {"Echo Mamá"}; return true; }
  bool actual(Actual&, std::string&) override { return false; }
  Resultado alternar(const Tarjeta&) override { return {}; }
  std::vector<AudioInfo> audios() override { return {}; }
  uint32_t espacioLibre() override { return 0; }
  bool borrarAudio(const std::string&, std::string&) override { return false; }
  std::string estadoBt() override { return "{}"; }
  bool explorarBt(bool, std::string&) override { return true; }
  bool elegirBt(size_t, std::string&) override { return true; }
  void olvidarBt() override {}
  std::string diagnostico() override { return "{}"; }
  void coleccionGuardada(const Coleccion&) override {}
  bool accesoSpotify(const std::string& c, const std::string& a, std::string& url, std::string&) override {
    archivo = a;
    url = "https://accounts.spotify.com/authorize?client_id=" + c;
    return true;
  }
  bool terminarSpotify(const std::string& u, std::string& e) override {
    if (u.find("code=") == std::string::npos) { e = "Pega la dirección completa"; return false; }
    return true;
  }
  void lugarCambiado() override { cambios++; }
};

void web_de_lugares() {
  RelojFalso reloj;
  AlmacenFalso a;
  configuracionAntigua(a);
  a.f["cards.json"] = "{\"v\":2,\"echo\":\"Echo Dot Salón\",\"cards\":[]}";
  ServiciosLugar s;
  Acceso acceso{a, reloj};
  Web web{acceso, a, s};
  Lugares l(a);
  l.cargar("Echo Dot Salón");
  web.lugares(&l);
  std::string clave = std::string(47, 'a') + "1";
  auto pet = [&](const std::string& ruta, const std::string& cuerpo) {
    Peticion p;
    p.metodo = "POST";
    p.ruta = ruta;
    p.cuerpo = cuerpo;
    p.cabeceras = {{"host", "tocadiscos.local"}, {"content-type", "application/json"}, {"x-mando", clave}};
    return web.atender(p);
  };
  pet("/pair", "{}");
  web.boton();
  Respuesta r = pet("/places", "{}");
  TEST_ASSERT_EQUAL(200, r.codigo);
  JsonDocument d = json(r.json);
  TEST_ASSERT_EQUAL_STRING("casa", d["actual"] | "");
  TEST_ASSERT_TRUE(d["lugares"][0]["spotify"] | false);
  TEST_ASSERT_EQUAL_STRING("Echo Dot-ABC", d["lugares"][0]["bt"] | "");
  TEST_ASSERT_EQUAL_STRING("cliente", d["cliente"] | "");
  d = json(pet("/places", "{\"action\":\"add\",\"nombre\":\"Casa de mamá\"}").json);
  std::string id = d["lugares"][1]["id"] | "";
  TEST_ASSERT_EQUAL_STRING("Casa de mamá", d["lugares"][1]["nombre"] | "");
  r = pet("/places", "{\"action\":\"wifi\",\"id\":\"" + id + "\",\"ssid\":\"Mamá\",\"clave\":\"clave-de-mama\"}");
  TEST_ASSERT_EQUAL(200, r.codigo);
  TEST_ASSERT_EQUAL(-1, (int)r.json.find("clave-de-mama"));  // la clave no vuelve
  TEST_ASSERT_EQUAL(400, pet("/places", "{\"action\":\"spotify\",\"id\":\"" + id + "\",\"cliente\":\"corto\"}").codigo);
  d = json(pet("/places", "{\"action\":\"spotify\",\"id\":\"" + id + "\",\"cliente\":\"0123456789abcdef0123456789abcdef\"}").json);
  TEST_ASSERT_EQUAL(0, (int)std::string(d["url"] | "").find("https://accounts.spotify.com/authorize"));
  TEST_ASSERT_EQUAL_STRING(("auth-" + id + ".json").c_str(), s.archivo.c_str());
  TEST_ASSERT_EQUAL(400, pet("/places", "{\"action\":\"spotify_end\",\"url\":\"nada\"}").codigo);
  TEST_ASSERT_EQUAL(200, pet("/places", "{\"action\":\"spotify_end\",\"url\":\"http://127.0.0.1:8989/login?code=x\"}").codigo);
  TEST_ASSERT_EQUAL(1, s.cambios);
  TEST_ASSERT_EQUAL(200, pet("/places", "{\"action\":\"echo\",\"echo\":\"Echo Cocina\"}").codigo);
  TEST_ASSERT_EQUAL(2, s.cambios);
  d = json(pet("/info", "{}").json);
  TEST_ASSERT_EQUAL_STRING("Casa", d["lugar"] | "");
  TEST_ASSERT_EQUAL_STRING("Echo Cocina", d["data"]["echo"] | "");
  TEST_ASSERT_EQUAL(400, pet("/places", "{\"action\":\"delete\",\"id\":\"casa\"}").codigo);
  TEST_ASSERT_EQUAL(200, pet("/places", "{\"action\":\"delete\",\"id\":\"" + id + "\"}").codigo);
  TEST_ASSERT_EQUAL(400, pet("/places", "{\"action\":\"volar\"}").codigo);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(migra_una_configuracion_antigua);
  RUN_TEST(elige_el_lugar_por_el_wifi_visible);
  RUN_TEST(valida_lugares_y_redes);
  RUN_TEST(lo_suelto_por_usb_va_al_lugar_actual);
  RUN_TEST(spotify_usa_la_cuenta_del_lugar);
  RUN_TEST(acceso_a_spotify_desde_el_movil);
  RUN_TEST(altavoz_por_lugar_sin_borrar_vinculos_ajenos);
  RUN_TEST(web_de_lugares);
  return UNITY_END();
}
