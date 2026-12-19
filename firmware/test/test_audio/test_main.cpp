// Reproductor local (#3) y enlace Bluetooth (#2) con archivos reales del
// repositorio y una radio simulada. Descodifica las canciones completas.
#include <unity.h>
#include <cmath>
#include "../dobles.h"
#include "nucleo/local.h"
using namespace td;

void setUp() {}
void tearDown() {}

static MediosDisco medios() {
  MediosDisco m;
  m.rutas["track2"] = raiz("pruebas/mp3/track2.mp3");
  m.rutas["track3"] = raiz("pruebas/mp3/track3.mp3");
  m.rutas["0001"] = raiz("pruebas/sd/mp3/0001.mp3");
  m.rutas["0002"] = raiz("pruebas/sd/mp3/0002.mp3");
  m.rutas["0003"] = raiz("pruebas/sd/mp3/0003.mp3");
  m.rutas["tono8"] = raiz("firmware/test/datos/tono-8k-mono.mp3");
  m.rutas["tono32"] = raiz("firmware/test/datos/tono-32k-estereo.mp3");
  m.rutas["basura"] = raiz("firmware/test/datos/basura.mp3");
  return m;
}

// Crea un banco con altavoz emparejado (bt.json antes de construir Enlace)
struct Prueba {
  RelojFalso reloj;
  AlmacenFalso almacen;
  RadioFalsa radio;
  MediosDisco m = medios();
  Enlace* enlace;
  SesionLocal* s;
  Prueba(bool emparejado = true) {
    if (emparejado) almacen.f["bt.json"] = R"({"addr":"0070070AC740","name":"Echo Dot-K4P"})";
    enlace = new Enlace(radio, almacen, reloj);
    s = new SesionLocal(m, *enlace, reloj);
  }
  ~Prueba() { delete s; delete enlace; }
  void conectar() { enlace->alConectar(); enlace->alAudio(true); s->paso(); }
  // Productor y consumidor alternos como en la placa: devuelve muestras emitidas
  uint64_t tocar(int16_t* pico = nullptr, uint32_t max_ms = 400000) {
    Muestra buf[512];
    uint64_t total = 0;
    for (int vuelta = 0; vuelta < 4000000; vuelta++) {
      while (s->producir()) {}
      s->leer(buf, 512);
      for (auto& x : buf) {
        if (x.l || x.r) total++;
        if (pico) { int a = std::abs((int)x.l); if (a > *pico) *pico = (int16_t)a; }
      }
      reloj.t += 11;  // 512 muestras ≈ 11,6 ms
      s->paso();
      if (s->estado() != EstadoLocal::Sonando || reloj.t > max_ms + 10000) break;
    }
    return total;
  }
};

static void esperado(const char* id, int hz, int canales, double segundos, int tolerancia = 80) {
  MediosDisco m = medios();
  Bloques* b = m.abrir(id);
  Analisis a = analizar(*b);
  m.cerrar(b);
  TEST_ASSERT_TRUE_MESSAGE(a.valido, id);
  TEST_ASSERT_EQUAL_MESSAGE(hz, a.hz, id);
  TEST_ASSERT_EQUAL_MESSAGE(canales, a.canales, id);
  TEST_ASSERT_INT_WITHIN_MESSAGE(tolerancia, (int)(segundos * 1000), (int)a.ms, id);
}

void analiza_formatos() {
  esperado("track2", 22050, 1, 125.1265);
  esperado("track3", 22050, 1, 67.422);
  esperado("0001", 44100, 2, 9.5086);  // con etiqueta ID3
  esperado("0002", 44100, 2, 125.0743);
  esperado("0003", 48000, 2, 67.368);
  esperado("tono8", 8000, 1, 2.0, 260);  // retardo del codificador: 1105 muestras + trama Info
  esperado("tono32", 32000, 2, 3.0, 120);
  MediosDisco m = medios();
  Bloques* b = m.abrir("basura");
  Analisis a = analizar(*b);
  m.cerrar(b);
  TEST_ASSERT_FALSE(a.valido);
  TEST_ASSERT_EQUAL_STRING("No es un MP3 válido", a.motivo.c_str());
}

static void completo(const char* id, double segundos) {
  Prueba p;
  TEST_ASSERT_TRUE(p.s->iniciar(id, 100));
  TEST_ASSERT_EQUAL(EstadoLocal::Conectando, p.s->estado());
  p.conectar();
  TEST_ASSERT_EQUAL(EstadoLocal::Sonando, p.s->estado());
  p.tocar();
  TEST_ASSERT_EQUAL_MESSAGE(EstadoLocal::Terminado, p.s->estado(), id);
  double s = p.s->msEnviados() / 1000.0;
  char msg[120];
  snprintf(msg, sizeof msg, "%s: %.3f s emitidos, esperado %.3f, faltas %u", id, s, segundos, p.s->faltas());
  TEST_ASSERT_TRUE_MESSAGE(std::fabs(s - segundos) < 0.25, msg);  // silencios iniciales y relleno del codificador
  TEST_ASSERT_EQUAL_MESSAGE(0, p.s->faltas(), msg);
  TEST_ASSERT_EQUAL(0, p.m.abiertos);  // archivo cerrado al terminar
  p.s->parar();
  TEST_ASSERT_EQUAL(1, p.radio.cuenta("desconectar"));  // libera el Bluetooth
  printf("%s\n", msg);
}

void canciones_completas_reducidas() { completo("track2", 125.13); completo("track3", 67.42); }
void canciones_completas_originales() { completo("0002", 125.07); completo("0003", 67.37); }
void voz_y_tonos() { completo("0001", 9.5); completo("tono8", 2.0); completo("tono32", 3.0); }

void repetir_sin_fugas() {
  Prueba p;
  for (int i = 0; i < 3; i++) {
    TEST_ASSERT_TRUE(p.s->iniciar("0001", 70));
    p.conectar();
    p.tocar();
    TEST_ASSERT_EQUAL(EstadoLocal::Terminado, p.s->estado());
    p.s->parar();
    TEST_ASSERT_EQUAL(0, p.m.abiertos);
  }
}

// En reposo no hay anillo ni decodificador: el TLS de Spotify necesita esa memoria
void memoria_solo_con_audio() {
  Prueba p;
  TEST_ASSERT_FALSE(p.s->memoriaReservada());
  TEST_ASSERT_TRUE(p.s->iniciar("tono8", 70));
  TEST_ASSERT_TRUE(p.s->memoriaReservada());
  p.conectar();
  p.tocar();
  TEST_ASSERT_EQUAL(EstadoLocal::Terminado, p.s->estado());
  TEST_ASSERT_FALSE(p.s->memoriaReservada());
  TEST_ASSERT_TRUE(p.s->iniciar("tono8", 70));
  p.s->parar();
  TEST_ASSERT_FALSE(p.s->memoriaReservada());
  Muestra buf[64];
  buf[0].l = 99;
  p.s->leer(buf, 64);  // el callback de Bluetooth puede seguir llamando: silencio
  TEST_ASSERT_EQUAL(0, buf[0].l);
  TEST_ASSERT_FALSE(p.s->iniciar("no-existe", 70));
  TEST_ASSERT_FALSE(p.s->memoriaReservada());
}

void ausente_corrupto_y_sin_altavoz() {
  Prueba p;
  TEST_ASSERT_FALSE(p.s->iniciar("no-existe", 70));
  TEST_ASSERT_EQUAL_STRING("Audio no encontrado", p.s->motivo().c_str());
  TEST_ASSERT_EQUAL(0, p.radio.cuenta("conectar"));  // no molesta al altavoz
  TEST_ASSERT_TRUE(p.s->iniciar("basura", 70));
  p.conectar();
  p.tocar();
  TEST_ASSERT_EQUAL(EstadoLocal::Error, p.s->estado());
  TEST_ASSERT_EQUAL_STRING("No es un MP3 válido", p.s->motivo().c_str());
  TEST_ASSERT_EQUAL(0, p.m.abiertos);
  Prueba q(false);
  TEST_ASSERT_FALSE(q.s->iniciar("track3", 70));
  TEST_ASSERT_EQUAL_STRING("Sin altavoz Bluetooth. Empareja uno en Ajustes.", q.s->motivo().c_str());
}

void truncado_termina_bien() {
  Prueba p;
  p.m.truncar["track3"] = 404532 * 6 / 10 + 77;  // corte en mitad de un fotograma
  TEST_ASSERT_TRUE(p.s->iniciar("track3", 70));
  p.conectar();
  p.tocar();
  TEST_ASSERT_EQUAL(EstadoLocal::Terminado, p.s->estado());
  TEST_ASSERT_INT_WITHIN(1000, 40452, p.s->msEnviados());
  Bloques* b = p.m.abrir("track3");
  Analisis a = analizar(*b);
  p.m.cerrar(b);
  TEST_ASSERT_TRUE(a.valido);
}

void error_de_lectura() {
  Prueba p;
  p.m.fallo_lectura = true;
  TEST_ASSERT_TRUE(p.s->iniciar("track2", 70));
  p.conectar();
  p.tocar();
  TEST_ASSERT_EQUAL(EstadoLocal::Error, p.s->estado());
  TEST_ASSERT_EQUAL_STRING("Error de lectura", p.s->motivo().c_str());
}

void pausa_reanuda_y_cancela() {
  Prueba p;
  TEST_ASSERT_TRUE(p.s->iniciar("track2", 70));
  p.conectar();
  p.tocar(nullptr, 2000);  // reloj empieza en 1000: ~1 s de audio
  TEST_ASSERT_EQUAL(EstadoLocal::Sonando, p.s->estado());
  uint32_t antes = p.s->msEnviados();
  p.s->pausar();
  Muestra buf[512];
  for (int i = 0; i < 50; i++) {
    while (p.s->producir()) {}
    p.s->leer(buf, 512);
    for (auto& x : buf) TEST_ASSERT_EQUAL(0, x.l);  // silencio en pausa
  }
  TEST_ASSERT_EQUAL(antes, p.s->msEnviados());  // no avanza
  TEST_ASSERT_EQUAL(0, p.s->faltas());
  p.s->reanudar();
  TEST_ASSERT_EQUAL(EstadoLocal::Sonando, p.s->estado());
  while (p.s->producir()) {}
  p.s->leer(buf, 512);
  TEST_ASSERT_GREATER_THAN(antes, p.s->msEnviados());
  p.s->parar();
  TEST_ASSERT_EQUAL(EstadoLocal::Inactivo, p.s->estado());
  TEST_ASSERT_EQUAL(0, p.m.abiertos);
  TEST_ASSERT_FALSE(p.s->producir());
  p.s->leer(buf, 512);
  TEST_ASSERT_EQUAL(0, buf[0].l);
}

void faltas_registradas() {
  Prueba p;
  TEST_ASSERT_TRUE(p.s->iniciar("track2", 70));
  p.conectar();
  Muestra buf[512];
  p.s->leer(buf, 512);  // consumidor sin productor
  TEST_ASSERT_EQUAL(1, p.s->faltas());
}

void ganancia_conservadora() {
  int16_t alto = 0, bajo = 0;
  {
    Prueba p;
    p.s->iniciar("tono32", 100);
    p.conectar();
    p.tocar(&alto);
  }
  {
    Prueba p;
    p.s->iniciar("tono32", 50);
    p.conectar();
    p.tocar(&bajo);
  }
  TEST_ASSERT_INT_WITHIN(alto / 20, alto / 2, bajo);
  TEST_ASSERT_LESS_THAN(32767, alto);  // sin recortes
}

void enlace_reintentos_y_perdida() {
  Prueba p;
  TEST_ASSERT_TRUE(p.enlace->solicitar());
  TEST_ASSERT_EQUAL(1, p.radio.cuenta("conectar 0070070AC740"));
  for (int i = 0; i < 3; i++) { p.reloj.t += Enlace::ESPERA_CONEXION; p.enlace->paso(); p.reloj.t += Enlace::PAUSA_REINTENTO; p.enlace->paso(); }
  TEST_ASSERT_EQUAL(3, p.radio.cuenta("conectar"));  // reintentos limitados
  TEST_ASSERT_EQUAL(EstadoEnlace::Error, p.enlace->estado());
  TEST_ASSERT_EQUAL_STRING("El altavoz Bluetooth no responde. ¿Está encendido y cerca?", p.enlace->motivo().c_str());
  TEST_ASSERT_NULL(strstr(p.enlace->motivo().c_str(), "0070"));  // sin identificadores
  // nueva solicitud tras el error
  TEST_ASSERT_TRUE(p.enlace->solicitar());
  p.enlace->alConectar();
  TEST_ASSERT_TRUE(p.enlace->conectado());
  p.enlace->alDesconectar();  // se cae el enlace en uso
  TEST_ASSERT_EQUAL(1, p.enlace->perdidas());
  p.reloj.t += Enlace::PAUSA_REINTENTO;
  p.enlace->paso();
  TEST_ASSERT_EQUAL(EstadoEnlace::Conectando, p.enlace->estado());
  p.enlace->alConectar();
  p.enlace->liberar();
  TEST_ASSERT_EQUAL(EstadoEnlace::Libre, p.enlace->estado());
  TEST_ASSERT_EQUAL(0, p.radio.cuenta("olvidar"));  // conserva el vínculo
  p.enlace->alConectar();  // el altavoz conecta por su cuenta sin pedirlo
  TEST_ASSERT_FALSE(p.enlace->conectado());
}

void enlace_autenticacion_fallida() {
  Prueba p;
  p.enlace->solicitar();
  p.enlace->alFalloAutenticacion();
  TEST_ASSERT_NOT_EQUAL(EstadoEnlace::Error, p.enlace->estado());  // un fallo se reintenta (como en la prueba real)
  p.enlace->alDesconectar();
  p.reloj.t += Enlace::PAUSA_REINTENTO;
  p.enlace->paso();
  p.enlace->alFalloAutenticacion();
  TEST_ASSERT_EQUAL(EstadoEnlace::Error, p.enlace->estado());
  TEST_ASSERT_EQUAL_STRING("El altavoz rechazó el vínculo. Vuelve a emparejarlo en Ajustes.", p.enlace->motivo().c_str());
}

void dos_altavoces_cercanos() {
  Prueba p(false);
  TEST_ASSERT_TRUE(p.enlace->explorar());
  Direccion a{0, 0x70, 7, 0x0A, 0xC7, 0x40}, b{0xF0, 0x81, 0x73, 0x11, 0x22, 0x33};
  p.enlace->alEncontrar("Echo Dot-K4P", a, -60);
  p.enlace->alEncontrar("Echo Dot-K4P", b, -40);  // mismo nombre, otro aparato
  p.enlace->alEncontrar("Echo Dot-K4P", b, -38);
  p.enlace->alEncontrar("", b, -38);
  TEST_ASSERT_EQUAL(2, p.enlace->encontrados().size());
  TEST_ASSERT_EQUAL_STRING("C740", p.enlace->encontrados()[0].corto().c_str());
  TEST_ASSERT_EQUAL(0, p.radio.cuenta("conectar"));  // nunca conecta por estar visible
  std::string e;
  TEST_ASSERT_TRUE(p.enlace->elegir(0, e));
  TEST_ASSERT_EQUAL(1, p.radio.cuenta("conectar 0070070AC740"));
  TEST_ASSERT_TRUE(p.enlace->aceptar(a));
  TEST_ASSERT_FALSE(p.enlace->aceptar(b));
  std::string g;
  TEST_ASSERT_TRUE(p.almacen.leer("bt.json", g));
  // la identidad persiste tras un reinicio
  Enlace otro(p.radio, p.almacen, p.reloj);
  TEST_ASSERT_TRUE(otro.emparejado());
  TEST_ASSERT_EQUAL_STRING("Echo Dot-K4P", otro.nombreDestino().c_str());
  otro.olvidar();
  TEST_ASSERT_EQUAL(1, p.radio.cuenta("olvidar 0070070AC740"));
  TEST_ASSERT_FALSE(p.almacen.leer("bt.json", g));
}

void perdida_durante_audio() {
  Prueba p;
  p.s->iniciar("track3", 70);
  p.conectar();
  p.tocar(nullptr, 1500);
  p.enlace->alDesconectar();
  p.s->paso();
  TEST_ASSERT_EQUAL(EstadoLocal::Conectando, p.s->estado());  // pausa y reconecta
  p.reloj.t += Enlace::PAUSA_REINTENTO;
  p.s->paso();
  p.conectar();
  TEST_ASSERT_EQUAL(EstadoLocal::Sonando, p.s->estado());
  p.enlace->alDesconectar();
  p.s->paso();
  p.reloj.t += Enlace::PAUSA_REINTENTO;
  p.s->paso();
  p.reloj.t += Enlace::ESPERA_CONEXION;
  p.s->paso();
  TEST_ASSERT_EQUAL(EstadoLocal::Error, p.s->estado());  // agotado el reintento
  TEST_ASSERT_EQUAL(0, p.m.abiertos);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(analiza_formatos);
  RUN_TEST(canciones_completas_reducidas);
  RUN_TEST(canciones_completas_originales);
  RUN_TEST(voz_y_tonos);
  RUN_TEST(repetir_sin_fugas);
  RUN_TEST(memoria_solo_con_audio);
  RUN_TEST(ausente_corrupto_y_sin_altavoz);
  RUN_TEST(truncado_termina_bien);
  RUN_TEST(error_de_lectura);
  RUN_TEST(pausa_reanuda_y_cancela);
  RUN_TEST(faltas_registradas);
  RUN_TEST(ganancia_conservadora);
  RUN_TEST(enlace_reintentos_y_perdida);
  RUN_TEST(enlace_autenticacion_fallida);
  RUN_TEST(dos_altavoces_cercanos);
  RUN_TEST(perdida_durante_audio);
  return UNITY_END();
}
