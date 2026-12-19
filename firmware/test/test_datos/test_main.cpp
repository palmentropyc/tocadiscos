// Colección v1→v2, vínculos, avisos y reglas de cambio (#5, #8, #9).
#include <unity.h>
#include "../dobles.h"
#include "nucleo/acceso.h"
#include "nucleo/avisos.h"
#include "nucleo/sha256.h"
using namespace td;

void setUp() {}
void tearDown() {}

// cards.json tal como lo guardó el firmware MicroPython (json.dumps)
static const char* V1 = R"({"echo": "Echo Dot Sal\u00f3n", "cards": [{"id": "2ARuQCjfOMW878sfb6yYty", "title": "Doble Vida", "artist": "Joaqu\u00edn Sabina", "uid": "04a1b2c3"}, {"id": "4uLU6hMCjMI75M1A2tKUQC", "title": "Otra", "artist": "", "uid": ""}]})";

void migra_v1_sin_cambios() {
  Coleccion c;
  std::string e;
  TEST_ASSERT_TRUE_MESSAGE(desdeJson(V1, c, e), e.c_str());
  TEST_ASSERT_EQUAL_STRING("Echo Dot Salón", c.echo.c_str());
  TEST_ASSERT_EQUAL(2, c.cards.size());
  TEST_ASSERT_EQUAL_STRING("spotify", c.cards[0].src.c_str());
  TEST_ASSERT_EQUAL_STRING("2ARuQCjfOMW878sfb6yYty", c.cards[0].id.c_str());
  TEST_ASSERT_EQUAL_STRING("Joaquín Sabina", c.cards[0].artist.c_str());
  TEST_ASSERT_EQUAL_STRING("04A1B2C3", c.cards[0].uid.c_str());  // mayúsculas como en v1
  TEST_ASSERT_TRUE(c.avisos);
  // ida y vuelta estable
  Coleccion d;
  TEST_ASSERT_TRUE(desdeJson(aJson(c), d, e));
  TEST_ASSERT_EQUAL_STRING(aJson(c).c_str(), aJson(d).c_str());
  TEST_ASSERT_EQUAL_STRING(revision(c).c_str(), revision(d).c_str());
  TEST_ASSERT_NOT_NULL(strstr(aJson(c).c_str(), "\"v\":2"));
}

void tarjetas_mixtas() {
  const char* j = R"({"v":2,"echo":"Echo","avisos":false,"ganancia":55,"cards":[
    {"src":"local","id":"cuento-1","title":"Cuento","artist":"","uid":"04112233445566"},
    {"src":"spotify","id":"2ARuQCjfOMW878sfb6yYty","title":"Doble Vida","uid":"0A0B0C0D0E0F10111213"}]})";
  Coleccion c;
  std::string e;
  TEST_ASSERT_TRUE_MESSAGE(desdeJson(j, c, e), e.c_str());
  TEST_ASSERT_TRUE(c.cards[0].local());
  TEST_ASSERT_FALSE(c.avisos);
  TEST_ASSERT_EQUAL(55, c.ganancia);
  TEST_ASSERT_EQUAL_PTR(&c.cards[1], c.porUid("0A0B0C0D0E0F10111213"));
  TEST_ASSERT_NULL(c.porUid(""));
}

void rechaza(const char* j, const char* esperado) {
  Coleccion c = porDefecto();
  std::string e;
  TEST_ASSERT_FALSE_MESSAGE(desdeJson(j, c, e), j);
  TEST_ASSERT_EQUAL_STRING_MESSAGE(esperado, e.c_str(), j);
  TEST_ASSERT_EQUAL(1, c.cards.size());  // la salida no se toca
}

void validaciones() {
  rechaza("no es json", "Formato incorrecto");
  rechaza("[]", "Formato incorrecto");
  rechaza(R"({"echo":"","cards":[]})", "Elige un altavoz y usa hasta 60 tarjetas");
  rechaza(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":"a","uid":"0102"}]})", "Identificador NFC incorrecto");
  rechaza(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":"a","uid":"0102030G"}]})", "Identificador NFC incorrecto");
  rechaza(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":"a","uid":"01020304"},{"id":"4uLU6hMCjMI75M1A2tKUQC","title":"b","uid":"01020304"}]})",
          "Esa tarjeta ya está asignada");
  rechaza(R"({"echo":"E","cards":[{"id":"corto","title":"a"}]})", "Revisa el título y el enlace de Spotify");
  rechaza(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":"  "}]})", "Revisa el título y el enlace de Spotify");
  rechaza(R"({"echo":"E","cards":[{"src":"local","id":"../wifi","title":"a"}]})", "Elige un audio de la placa");
  rechaza(R"({"echo":"E","cards":[{"src":"local","id":"Mayus","title":"a"}]})", "Elige un audio de la placa");
  rechaza(R"({"echo":"E","cards":[{"src":"radio","id":"x","title":"a"}]})", "Fuente desconocida");
  rechaza(R"({"echo":"E","al_retirar":"siempre","cards":[]})", "Opción de retirada desconocida");
  {
    Coleccion c;
    std::string e;
    TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","cards":[]})", c, e));
    TEST_ASSERT_EQUAL_STRING("pausa", c.al_retirar.c_str());  // colecciones anteriores: como hasta ahora
    TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","al_retirar":"bloqueo","cards":[]})", c, e));
    TEST_ASSERT_EQUAL_STRING("bloqueo", c.al_retirar.c_str());
    TEST_ASSERT_NOT_EQUAL(std::string::npos, aJson(c).find("\"al_retirar\":\"bloqueo\""));
  }
  rechaza(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","tipo":"artist","title":"a"}]})", "Tipo de Spotify desconocido");
  rechaza(R"({"echo":"E","boton":"bailar","cards":[]})", "Opción del botón desconocida");
  {
    Coleccion c;
    std::string e;
    TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","cards":[]})", c, e));
    TEST_ASSERT_EQUAL_STRING("seguir", c.boton.c_str());
    TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","boton":"azar","cards":[]})", c, e));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, aJson(c).find("\"boton\":\"azar\""));
  }
  {
    Coleccion c;
    std::string e;
    TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","cards":[{"id":"37i9dQZF1DXcBWIGoYBM5M","tipo":"playlist","title":"Nanas"},
      {"id":"2ARuQCjfOMW878sfb6yYty","title":"Doble Vida"},{"src":"local","id":"cuento","tipo":"album","title":"c"}]})", c, e));
    TEST_ASSERT_EQUAL_STRING("spotify:playlist:37i9dQZF1DXcBWIGoYBM5M", c.cards[0].uri().c_str());
    TEST_ASSERT_TRUE(c.cards[0].lista());
    TEST_ASSERT_EQUAL_STRING("spotify:track:2ARuQCjfOMW878sfb6yYty", c.cards[1].uri().c_str());  // sin tipo: canción
    TEST_ASSERT_FALSE(c.cards[2].lista());  // lo local no tiene tipo
    std::string j = aJson(c);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, j.find("\"tipo\":\"playlist\""));
    TEST_ASSERT_EQUAL(j.find("\"tipo\""), j.rfind("\"tipo\""));  // solo la lista lo escribe
  }
  rechaza(R"({"echo":"E","cards":[{"src":"local","id":"a","title":"a"},{"src":"local","id":"a","title":"b"}]})", "Ese contenido ya tiene ficha");
  rechaza(R"({"v":3,"echo":"E","cards":[]})", "Versión de colección desconocida");
  rechaza(R"({"echo":"E","ganancia":200,"cards":[]})", "La ganancia debe estar entre 10 y 100");
  rechaza(R"({"echo":"a\nb","cards":[]})", "Texto demasiado largo o incorrecto");
  std::string largo = R"({"echo":"E","cards":[)";
  for (int i = 0; i < 61; i++) largo += std::string(i ? "," : "") + R"({"src":"local","id":"a)" + std::to_string(i) + R"(","title":"t"})";
  rechaza((largo + "]}").c_str(), "Elige un altavoz y usa hasta 60 tarjetas");
  // 80 caracteres con acentos (más bytes que caracteres) se aceptan
  std::string t;
  for (int i = 0; i < 80; i++) t += "á";
  Coleccion c;
  std::string e;
  TEST_ASSERT_TRUE(desdeJson(R"({"echo":"E","cards":[{"id":"2ARuQCjfOMW878sfb6yYty","title":")" + t + "\"}]}", c, e));
}

void sha_conocido() {
  TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", sha256hex("").c_str());
  TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", sha256hex("abc").c_str());
  std::string m(1000, 'a');
  TEST_ASSERT_EQUAL_STRING("41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3", sha256hex(m).c_str());
}

void vinculacion() {
  AlmacenFalso a;
  RelojFalso r;
  std::string clave(48, 'a'), otra(48, 'b'), e;
  // vinculos.json escrito por MicroPython: lista de huellas
  a.f["vinculos.json"] = "[\"" + sha256hex(clave) + "\"]";
  Acceso acc(a, r);
  TEST_ASSERT_TRUE(acc.vinculada(Acceso::huella(clave)));
  TEST_ASSERT_EQUAL_STRING("", Acceso::huella("corta").c_str());
  TEST_ASSERT_EQUAL_STRING("", Acceso::huella(std::string(48, 'A')).c_str());
  std::string h = Acceso::huella(otra);
  TEST_ASSERT_FALSE(acc.vinculada(h));
  TEST_ASSERT_TRUE(acc.solicitar(h, e));
  TEST_ASSERT_FALSE(acc.solicitar(Acceso::huella(std::string(48, 'c')), e));  // otra pendiente
  r.t += 61000;
  TEST_ASSERT_FALSE(acc.pendiente());  // caduca al minuto
  TEST_ASSERT_TRUE(acc.solicitar(h, e));
  acc.confirmar();
  TEST_ASSERT_TRUE(acc.vinculada(h));
  for (char c = '0'; c < '7'; c++) { acc.solicitar(Acceso::huella(std::string(48, c)), e); acc.confirmar(); }
  TEST_ASSERT_EQUAL(6, acc.cuantas());  // solo las seis últimas
  TEST_ASSERT_FALSE(acc.vinculada(h));
  acc.olvidar();
  Acceso nueva(a, r);
  TEST_ASSERT_EQUAL(0, nueva.cuantas());
}

void escritura_interrumpida() {
  AlmacenFalso a;
  a.f["cards.json"] = V1;
  a.cortar = true;
  Coleccion c;
  std::string e;
  desdeJson(V1, c, e);
  c.cards.clear();
  TEST_ASSERT_FALSE(a.escribir("cards.json", aJson(c)));
  std::string s;
  TEST_ASSERT_TRUE(a.leer("cards.json", s));
  TEST_ASSERT_EQUAL_STRING(V1, s.c_str());  // la versión válida anterior sigue ahí
}

void zumbador() {
  RelojFalso r;
  PinFalso p(r);
  Zumbador z(p, r);
  z.aviso(Evento::Desconocida);  // tres notas de 50 ms
  for (int i = 0; i < 100; i++) { r.t += 5; z.paso(); }
  TEST_ASSERT_EQUAL(3, p.pulsos());
  TEST_ASSERT_EQUAL(50, p.cambios[1].first - p.cambios[0].first);
  TEST_ASSERT_FALSE(z.sonando());
  z.aviso(Evento::Error);  // dentro de 1,2 s: se descarta
  TEST_ASSERT_EQUAL(3, p.pulsos());
  r.t += 1300;
  z.aviso(Evento::Aceptada);  // sube: do y sol
  for (int i = 0; i < 100; i++) { r.t += 5; z.paso(); }
  TEST_ASSERT_EQUAL(5, p.pulsos());
  TEST_ASSERT_EQUAL(1047, p.cambios[6].second);
  TEST_ASSERT_EQUAL(1568, p.cambios[8].second);
  r.t += 2000;
  z.silenciar(true);
  z.aviso(Evento::Aceptada);
  for (int i = 0; i < 50; i++) { r.t += 5; z.paso(); }
  TEST_ASSERT_EQUAL(5, p.pulsos());
  TEST_ASSERT_EQUAL(0, p.cambios.back().second);  // siempre acaba en silencio
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(migra_v1_sin_cambios);
  RUN_TEST(tarjetas_mixtas);
  RUN_TEST(validaciones);
  RUN_TEST(sha_conocido);
  RUN_TEST(vinculacion);
  RUN_TEST(escritura_interrumpida);
  RUN_TEST(zumbador);
  return UNITY_END();
}
