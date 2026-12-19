#include <esp_heap_caps.h>
// Firmware único del tocadiscos para ESP32-D0WD-V3 de 4 MB.
// Tareas: bucle principal (botón, NFC, coordinación, avisos, consola),
// web (puerto 80), Spotify (HTTPS, una petición cada vez), productor MP3 y
// las de la pila Bluetooth.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <deque>
#include <mutex>
#include "almacen.h"
#include "bt.h"
#include "nucleo/coordinador.h"
#include "nucleo/lugares.h"
#include "nucleo/pn532.h"
#include "nucleo/reproductor.h"
#include "nucleo/sha256.h"
#include "nucleo/web.h"
#include "red.h"

extern const char index_html[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

using namespace td;

static const char* VERSION = "1.0.0 " __DATE__ " " __TIME__;
static const int PIN_BOTON = 0, PIN_ZUMBADOR = 25, PIN_CS = 27;
static const int PIN_BOTON_EXTERNO = 33;  // pulsador a GND; hace lo mismo que BOOT
static const bool ZUMBADOR_ACTIVO_BAJO = true;  // DAOKAI B0B5D6NDM2

// ---------- Hardware ----------
struct RelojPlaca : Reloj {
  uint32_t ms() override { return millis(); }
  void dormir(uint32_t d) override { delay(d); }
} reloj;

// Nota por PWM (canal LEDC 7). En silencio se suelta el PWM y el pin queda
// en reposo: alto, porque el módulo se activa a nivel bajo.
struct PinZumbador : Pin {
  bool pwm = false;
  void tono(uint16_t hz) override {
    if (hz) {
      if (!pwm) { ledcAttachPin(PIN_ZUMBADOR, 7); pwm = true; }
      ledcWriteTone(7, hz);
      return;
    }
    if (pwm) { ledcWriteTone(7, 0); ledcDetachPin(PIN_ZUMBADOR); pwm = false; }
    pinMode(PIN_ZUMBADOR, OUTPUT);
    digitalWrite(PIN_ZUMBADOR, ZUMBADOR_ACTIVO_BAJO ? HIGH : LOW);
  }
} pin_zumbador;

struct SpiPn532 : BusSpi {
  SPIClass* spi = nullptr;
  void seleccionar(bool a) override {
    if (a) { spi->beginTransaction(SPISettings(500000, LSBFIRST, SPI_MODE0)); digitalWrite(PIN_CS, LOW); }
    else { digitalWrite(PIN_CS, HIGH); spi->endTransaction(); }
  }
  void escribir(const uint8_t* d, size_t n) override { for (size_t i = 0; i < n; i++) spi->transfer(d[i]); }
  void leer(uint8_t* d, size_t n) override { for (size_t i = 0; i < n; i++) d[i] = spi->transfer(0); }
  void esperarUs(uint32_t us) override { delayMicroseconds(us); }
  void dormirMs(uint32_t ms) override { delay(ms); }
} bus_nfc;

// ---------- Estado global ----------
AlmacenLfs almacen;
MediosFs medios;
HttpTls http;
Spotify spotify(http, almacen, reloj);
Lugares lugares(almacen);
RadioA2dp radio;
Enlace* enlace;
SesionLocal* sesion;
Zumbador zumbador(pin_zumbador, reloj);
Pn532 pn532(bus_nfc);
Sondeo sondeo(pn532, reloj);
bool hay_lector = false;
std::mutex m_coord, m_tls;  // coordinador (bucle y web) y Spotify (una TLS cada vez)
uint32_t aprender_desde = 0;
bool aprendiendo_ = false;
uint32_t heap_minimo = UINT32_MAX;
// Diagnóstico del cableado (TD DIAG): mientras dura, las tarjetas y el botón
// solo se muestran, no reproducen nada. Caduca 60 s después de la última orden.
uint32_t diag_hasta = 0;
bool enDiagnostico() { return diag_hasta && (int32_t)(diag_hasta - millis()) > 0; }

std::string echo_lugar;  // Echo del lugar actual; protegido por m_tls

// ---------- Ejecutor de Spotify ----------
struct EjecutorPlaca : Ejecutor {
  std::mutex m;
  std::deque<Orden> pendientes;
  std::deque<std::pair<uint32_t, Resultado>> hechos;
  SemaphoreHandle_t aviso = xSemaphoreCreateBinary();
  Coordinador* coord = nullptr;
  void encargar(const Orden& o) override {
    { std::lock_guard<std::mutex> g(m); pendientes.push_back(o); }
    xSemaphoreGive(aviso);
  }
  bool recoger(uint32_t& gen, Resultado& r) override {
    std::lock_guard<std::mutex> g(m);
    if (hechos.empty()) return false;
    gen = hechos.front().first;
    r = hechos.front().second;
    hechos.pop_front();
    return true;
  }
  static void tarea(void* p) {
    auto* self = (EjecutorPlaca*)p;
    while (true) {
      // En reposo, cada minuto: token al día y Echo localizado, para que una
      // tarjeta solo tenga que mandar el play.
      if (xSemaphoreTake(self->aviso, pdMS_TO_TICKS(millis() < 60000 ? 5000 : 60000)) != pdTRUE) {  // al arrancar, cuanto antes
        if (WiFi.status() == WL_CONNECTED && !sesion->memoriaReservada()) {
          std::lock_guard<std::mutex> g(m_tls);
          spotify.mantener(echo_lugar);
        }
        continue;
      }
      while (true) {
        Orden o;
        {
          std::lock_guard<std::mutex> g(self->m);
          if (self->pendientes.empty()) break;
          o = self->pendientes.front();
          self->pendientes.pop_front();
        }
        Resultado r;
        if (!self->coord->vigente(o.gen)) r.r = Res::Cancelada;
        else {
          std::lock_guard<std::mutex> g(m_tls);
          uint32_t gen = o.gen;
          r = spotify.accion(o.uri, o.modo, o.destino, o.esperas, [self, gen] { return self->coord->vigente(gen); });
        }
        Serial.printf("Spotify %s %s\n", nombre(r.r), r.motivo.c_str());
        std::lock_guard<std::mutex> g(self->m);
        self->hechos.push_back({o.gen, r});
      }
    }
  }
} ejecutor;

Coordinador* coord;

// La colección con el Echo de Spotify del lugar actual (vacío: falta elegirlo).
Coleccion conEchoDelLugar(Coleccion c) {
  Lugar l;
  if (lugares.actual(l)) c.echo = l.echo;
  return c;
}

// Cuenta de Spotify, altavoz Bluetooth y Echo del lugar actual.
void aplicarLugar();

// ---------- Servicios para la web ----------
struct ServiciosPlaca : Servicios {
  std::string ip() override { return WiFi.localIP().toString().c_str(); }
  bool lector() override { return hay_lector && sondeo.disponible(); }
  std::string ultimoUid() override { return sondeo.uid(); }
  void aprender(bool a) override { aprendiendo_ = a; aprender_desde = millis(); }
  bool aprendiendo() override {
    if (aprendiendo_ && millis() - aprender_desde > 90000) aprendiendo_ = false;
    return aprendiendo_;
  }
  bool dispositivos(std::vector<std::string>& n, std::string& e) override {
    if (sesion->memoriaReservada()) {  // un TLS no cabe junto al audio local abierto
      e = "Espera a que termine el audio de la placa";
      return false;
    }
    std::lock_guard<std::mutex> g(m_tls);
    bool ok = spotify.dispositivos(n, e);
    if (!ok) Serial.printf("Web: altavoces de Spotify: %s (heap %u bloque %u)\n", e.c_str(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    return ok;
  }
  bool actual(Actual& a, std::string& e) override {
    if (sesion->memoriaReservada()) {  // un TLS no cabe junto al audio local abierto
      e = "Espera a que termine el audio de la placa";
      return false;
    }
    std::lock_guard<std::mutex> g(m_tls);
    bool ok = spotify.actual(a, e);
    if (!ok) Serial.printf("Web: canción actual: %s (heap %u bloque %u)\n", e.c_str(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    return ok;
  }
  Resultado alternar(const Tarjeta& t) override {
    uint32_t id;
    { std::lock_guard<std::mutex> g(m_coord); id = coord->alternar(t); }
    Resultado r;
    for (int i = 0; i < 300; i++) {  // hasta 30 s: conexión Bluetooth incluida
      { std::lock_guard<std::mutex> g(m_coord); if (coord->resultado(id, r)) return r; }
      delay(100);
    }
    return {Res::Error, "Sin respuesta a tiempo"};
  }
  std::vector<AudioInfo> audios() override { return medios.listar(almacen); }
  uint32_t espacioLibre() override { return medios.libre(); }
  bool borrarAudio(const std::string& id, std::string& e) override {
    { std::lock_guard<std::mutex> g(m_coord);
      if (sesion->id() == id && sesion->estado() != EstadoLocal::Inactivo) { e = "Ese audio está sonando"; return false; } }
    bool ok = medios.borrar(id, e);
    if (ok) medios.listar(almacen);
    return ok;
  }
  std::string estadoBt() override {
    std::lock_guard<std::mutex> g(m_coord);
    JsonDocument d;
    static const char* n[] = {"libre", "conectando", "esperando", "conectado", "explorando", "error"};
    d["estado"] = n[(int)enlace->estado()];
    d["emparejado"] = enlace->emparejado();
    d["nombre"] = enlace->nombreDestino();
    d["motivo"] = enlace->motivo();
    JsonArray a = d["encontrados"].to<JsonArray>();
    for (auto& e : enlace->encontrados()) {
      JsonObject o = a.add<JsonObject>();
      o["nombre"] = e.nombre;
      o["corto"] = e.corto();
      o["rssi"] = e.rssi;
    }
    std::string s;
    serializeJson(d, s);
    return s;
  }
  bool explorarBt(bool activo, std::string& e) override {
    std::lock_guard<std::mutex> g(m_coord);
    if (!activo) { enlace->pararExploracion(); return true; }
    if (sesion->estado() != EstadoLocal::Inactivo || !enlace->explorar()) { e = "Espera a que termine el audio"; return false; }
    return true;
  }
  bool elegirBt(size_t i, std::string& e) override {
    std::lock_guard<std::mutex> g(m_coord);
    return enlace->elegir(i, e);
  }
  void olvidarBt() override {
    std::lock_guard<std::mutex> g(m_coord);
    sesion->parar();
    enlace->olvidar();
  }
  std::string diagnostico() override;
  bool accesoSpotify(const std::string& cliente, const std::string& archivo, std::string& url, std::string& e) override {
    uint8_t r[32];
    for (int i = 0; i < 32; i += 4) { uint32_t v = esp_random(); memcpy(r + i, &v, 4); }
    std::lock_guard<std::mutex> g(m_tls);
    url = spotify.iniciarAcceso(cliente, hex(r, 32), archivo);
    return true;
  }
  bool terminarSpotify(const std::string& pegado, std::string& e) override {
    if (sesion->memoriaReservada()) { e = "Espera a que termine el audio de la placa"; return false; }
    std::lock_guard<std::mutex> g(m_tls);
    bool ok = spotify.terminarAcceso(pegado, e);
    Serial.printf("Spotify: acceso desde el móvil %s %s\n", ok ? "guardado" : "fallido", e.c_str());
    return ok;
  }
  void lugarCambiado() override { aplicarLugar(); }
  void coleccionGuardada(const Coleccion& c) override {
    std::lock_guard<std::mutex> g(m_coord);
    coord->coleccion(conEchoDelLugar(c));
    zumbador.silenciar(!c.avisos);
  }
} servicios;

Acceso* acceso;
Web* web;

void aplicarLugar() {
  std::string id = lugares.idActual();
  Coleccion c = conEchoDelLugar(web->cargar());
  {
    std::lock_guard<std::mutex> g(m_tls);
    spotify.archivo(Lugares::archivoAuth(id));
    echo_lugar = c.echo;
  }
  std::lock_guard<std::mutex> g(m_coord);
  enlace->archivo(Lugares::archivoBt(id));
  coord->coleccion(c);
  Serial.printf("Lugar %s Echo «%s» altavoz «%s»\n", id.c_str(), c.echo.c_str(), enlace->nombreDestino().c_str());
}

std::string ServiciosPlaca::diagnostico() {
  JsonDocument d;
  d["version"] = VERSION;
  d["uptime_s"] = millis() / 1000;
  d["heap"] = ESP.getFreeHeap();
  d["heap_min"] = ESP.getMinFreeHeap();
  d["heap_bloque"] = ESP.getMaxAllocHeap();
  d["heap_8bit"] = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  d["heap_8bit_bloque"] = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  d["heap_32bit"] = heap_caps_get_free_size(MALLOC_CAP_32BIT) - heap_caps_get_free_size(MALLOC_CAP_8BIT);
  extern TaskHandle_t t_spotify, t_web, t_mp3;
  JsonObject pila = d["pila_libre"].to<JsonObject>();  // bytes sin usar nunca en cada tarea
  if (t_spotify) pila["spotify"] = uxTaskGetStackHighWaterMark(t_spotify);
  if (t_web) pila["web"] = uxTaskGetStackHighWaterMark(t_web);
  if (t_mp3) pila["mp3"] = uxTaskGetStackHighWaterMark(t_mp3);
  for (const char* n : {"loopTask", "BTC_TASK", "BTU_TASK", "BtAppT"}) {
    TaskHandle_t h = xTaskGetHandle(n);
    if (h) pila[n] = uxTaskGetStackHighWaterMark(h);
  }
  d["lugar"] = lugares.idActual();
  d["wifi"] = WiFi.SSID().c_str();
  d["wifi_rssi"] = WiFi.RSSI();
  d["ip"] = ip();
  d["hora"] = horaValida();
  d["fs_total"] = almacen.total();
  d["fs_usado"] = almacen.usado();
  d["sd"] = medios.sd();
  d["nfc"] = lector();
  d["nfc_fallos"] = sondeo.fallos();
  d["nfc_reinicios"] = sondeo.reinicios();
  std::lock_guard<std::mutex> g(m_coord);
  d["bt_pila"] = radio.estadoPila();
  d["bt_vinculos"] = radio.vinculados();
  d["bt_perdidas"] = enlace->perdidas();
  d["local"] = nombre(sesion->estado());
  d["local_id"] = sesion->id();
  d["local_ms"] = sesion->msEnviados();
  d["local_faltas"] = sesion->faltas();
  d["fuente"] = (int)coord->fuente();
  d["activa"] = coord->activa();
  std::string s;
  serializeJson(d, s);
  return s;
}

// ---------- Web ----------
WebServer servidor(80);
static const char* CABECERAS[] = {"Host", "Origin", "Content-Type", "X-Mando", "Content-Length"};

Peticion peticion() {
  Peticion p;
  p.metodo = servidor.method() == HTTP_GET ? "GET" : servidor.method() == HTTP_POST ? "POST" : "OTRO";
  p.ruta = servidor.uri().c_str();
  for (auto* h : CABECERAS) {
    std::string n = h;
    for (auto& c : n) c = tolower(c);
    if (servidor.hasHeader(h)) p.cabeceras[n] = servidor.header(h).c_str();
  }
  if (servidor.hasArg("plain")) p.cuerpo = servidor.arg("plain").c_str();
  return p;
}

void enviar(const Respuesta& r) {
  servidor.sendHeader("Cache-Control", "no-store");
  servidor.sendHeader("X-Content-Type-Options", "nosniff");
  servidor.sendHeader("X-Frame-Options", "DENY");
  servidor.sendHeader("Referrer-Policy", "no-referrer");
  servidor.sendHeader("Content-Security-Policy",
                      "default-src 'none'; connect-src 'self'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; img-src data: blob:; frame-ancestors 'none'");
  if (r.pagina) servidor.send_P(200, "text/html; charset=utf-8", index_html, index_html_end - index_html - 1);
  else servidor.send(r.codigo, "application/json", r.json.c_str());
}

bool subida_ok = false;
Respuesta subida_resp;

void alSubir() {
  HTTPUpload& u = servidor.upload();
  if (u.status == UPLOAD_FILE_START) {
    Peticion p = peticion();
    p.ruta = "/upload?id=" + std::string(servidor.arg("id").c_str());
    std::string id;
    subida_ok = web->permitirSubida(p, id, subida_resp);
    if (subida_ok && !medios.empezar(id)) { subida_ok = false; subida_resp = error(507, "No se pudo crear el archivo"); }
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (subida_ok && !medios.escribir(u.buf, u.currentSize)) { subida_ok = false; subida_resp = error(507, "No queda espacio en la placa"); medios.abortar(); }
  } else if (u.status == UPLOAD_FILE_END) {
    if (subida_ok) {
      AudioInfo a;
      if (medios.terminar(almacen, a)) {
        JsonDocument d;
        d["id"] = a.id; d["ms"] = a.ms; d["hz"] = a.hz; d["ch"] = a.canales; d["bytes"] = a.bytes;
        subida_resp = Respuesta();
        serializeJson(d, subida_resp.json);
      } else {
        subida_resp = error(400, a.motivo.empty() ? "No es un MP3 válido" : a.motivo);
      }
    }
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    medios.abortar();
    subida_ok = false;
    subida_resp = error(400, "Subida interrumpida");
  }
}

TaskHandle_t t_spotify = nullptr, t_web = nullptr, t_mp3 = nullptr;

void tareaWeb(void*) {
  servidor.collectHeaders(CABECERAS, 5);
  servidor.on("/upload", HTTP_POST, [] {
    if (subida_resp.json.empty()) subida_resp = error(400, "Falta el archivo");
    enviar(subida_resp);
    subida_resp = Respuesta();
  }, alSubir);
  servidor.onNotFound([] {
    Peticion p = peticion();
    if (p.cuerpo.size() > MAX_CONFIG) return enviar(error(413, "El archivo supera 18 kB"));
    enviar(web->atender(p));
  });
  servidor.begin();
  while (true) {
    servidor.handleClient();
    delay(2);
  }
}

// ---------- Productor MP3 ----------
void tareaProductor(void*) {
  while (true) {
    if (!sesion->producir()) delay(4);
    else taskYIELD();
  }
}

// ---------- Consola serie: provisión y migración por USB ----------
// TD INFO | TD LS | TD GET <n> | TD PUT <n> <bytes> | TD RM <n> | TD PAIR | TD TLS | TD BENCH <id> | TD BEEP [Hz] | TD AUDIOS | TD DIAG [FIN] | TD REBOOT
static bool nombrePermitido(const std::string& n, bool audio_ok) {
  static const char* conf[] = {"wifi.json", "auth.json", "cards.json", "vinculos.json", "bt.json", "lugares.json", "audios.json", "nombre.txt"};
  for (auto* c : conf) if (n == c) return true;
  for (const char* p : {"auth-", "bt-"}) {  // archivos de cada lugar: auth-l2.json, bt-casa.json
    size_t k = strlen(p);
    if (n.size() > k + 5 && n.size() <= k + 13 && n.compare(0, k, p) == 0 && n.compare(n.size() - 5, 5, ".json") == 0 &&
        n.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789", k) == n.size() - 5)
      return true;
  }
  if (audio_ok && n.size() > 6 && n.compare(0, 2, "a/") == 0 && n.compare(n.size() - 4, 4, ".mp3") == 0)
    return idLocalValido(n.substr(2, n.size() - 6));
  return false;
}

void consola() {
  static std::string linea;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (linea.size() < 200) linea += c; continue; }
    std::string l = linea;
    linea.clear();
    if (l.compare(0, 3, "TD ")) continue;
    char orden[8] = {}, nombre_[64] = {};
    unsigned long n = 0;
    sscanf(l.c_str() + 3, "%7s %63s %lu", orden, nombre_, &n);
    std::string o = orden, nom = nombre_;
    if (o == "INFO") Serial.printf("TD INFO %s\n", servicios.diagnostico().c_str());
    else if (o == "LS") {
      Serial.print("TD LS");
      for (const char* dir : {"/", "/a"}) {
        File d = LittleFS.open(dir);
        for (File f = d.openNextFile(); f; f = d.openNextFile())
          if (!f.isDirectory()) Serial.printf(" %s:%u", f.path(), (unsigned)f.size());
      }
      if (medios.sd())  // microSD: raíz y /mp3, carpetas con «/» final; para ver nombres que la lista de audios salta
        for (const char* dir : {"/", "/mp3"}) {
          File d = SD.open(dir);
          if (!d || !d.isDirectory()) continue;
          for (File f = d.openNextFile(); f; f = d.openNextFile())
            Serial.printf(" sd:%s%s:%u", f.path(), f.isDirectory() ? "/" : "", (unsigned)f.size());
        }
      Serial.println();
    } else if (o == "GET" && nombrePermitido(nom, false)) {
      std::string s;
      if (!almacen.leer(nom, s)) { Serial.println("TD ERR no existe"); continue; }
      Serial.printf("TD DATA %s\n", hex((const uint8_t*)s.data(), s.size()).c_str());
    } else if (o == "PUT" && nombrePermitido(nom, true) && n > 0 && n <= 6u * 1024 * 1024) {
      bool audio = nom.compare(0, 2, "a/") == 0;
      std::string destino = "/" + nom + ".tmp";
      File f = LittleFS.open(destino.c_str(), "w");
      if (!f) { Serial.println("TD ERR no se pudo crear"); continue; }
      Serial.println("TD READY");
      uint8_t buf[512];
      std::string pequeno;
      unsigned long recibidos = 0;
      uint32_t ultimo = millis();
      bool fallo = false;
      while (recibidos < n && millis() - ultimo < 5000) {
        int k = Serial.read(buf, std::min<unsigned long>(sizeof buf, n - recibidos));
        if (k <= 0) { delay(1); continue; }
        ultimo = millis();
        if (f.write(buf, k) != (size_t)k) fallo = true;
        if (!audio) pequeno.append((char*)buf, k);
        recibidos += k;
      }
      f.close();
      if (fallo || recibidos != n) { LittleFS.remove(destino.c_str()); Serial.println("TD ERR incompleto"); continue; }
      if (!audio) {  // configuración: escritura atómica y validación mínima
        LittleFS.remove(destino.c_str());
        bool json = nom.size() > 5 && nom.compare(nom.size() - 5, 5, ".json") == 0;
        JsonDocument d;
        if (json && deserializeJson(d, pequeno)) { Serial.println("TD ERR json"); continue; }
        if (nom == "cards.json") {
          Coleccion c;
          std::string e;
          if (!desdeJson(pequeno, c, e)) { Serial.printf("TD ERR %s\n", e.c_str()); continue; }
        }
        if (!almacen.escribir(nom, pequeno)) { Serial.println("TD ERR escritura"); continue; }
        Serial.printf("TD OK %s\n", sha256hex(pequeno).c_str());
      } else {
        std::string fin = "/" + nom;
        LittleFS.remove(fin.c_str());
        LittleFS.rename(destino.c_str(), fin.c_str());
        medios.listar(almacen);
        Serial.printf("TD OK %lu\n", recibidos);
      }
    } else if (o == "RM" && (nombrePermitido(nom, true)) && nom != "wifi.json" && nom.compare(0, 4, "auth") != 0) {
      Serial.println(LittleFS.remove(("/" + nom).c_str()) ? "TD OK" : "TD ERR no existe");
    } else if (o == "TLS") {  // solo lectura: lista de altavoces de Spotify y memoria durante TLS
      uint32_t antes = ESP.getFreeHeap(), bloque = ESP.getMaxAllocHeap(), t0 = millis();
      std::vector<std::string> n;
      std::string e;
      bool ok;
      { std::lock_guard<std::mutex> g(m_tls); ok = spotify.dispositivos(n, e); }
      Serial.printf("TD TLS ok=%d altavoces=%u ms=%u heap_antes=%u bloque_antes=%u heap_min=%u error=%s\n", ok, (unsigned)n.size(),
                    (unsigned)(millis() - t0), antes, bloque, ESP.getMinFreeHeap(), e.c_str());
    } else if (o == "BENCH") {  // descodifica sin Bluetooth ni sonido: velocidad y memoria
      Bloques* b = medios.abrir(nom);
      if (!b) { Serial.println("TD ERR no existe"); continue; }
      uint32_t h0 = ESP.getFreeHeap();
      {
        std::unique_ptr<Decodificador> d(new Decodificador());
        uint32_t h1 = ESP.getFreeHeap();
        Anillo a(1024);
        Muestra tmp[256];
        d->abrir(b, 70);
        uint32_t t0 = millis(), peor = 0;
        uint64_t salida = 0;
        while (true) {
          uint32_t t = micros();
          bool sigue = d->paso(a);
          uint32_t dt = micros() - t;
          if (dt > peor) peor = dt;
          size_t k;
          while ((k = a.sacar(tmp, 256)) > 0) salida += k;
          if (!sigue) break;
        }
        uint32_t ms = millis() - t0;
        Serial.printf("TD BENCH audio_ms=%u cpu_ms=%u x%.1f peor_paso_us=%u hz=%d ch=%d salida=%llu decoder_bytes=%u heap=%u error=%s\n",
                      d->msDescodificados(), ms, ms ? d->msDescodificados() / (float)ms : 0.f, peor, d->hz(), d->canales(),
                      salida, h0 - h1, ESP.getFreeHeap(), d->error().c_str());
      }
      medios.cerrar(b);
    } else if (o == "PAIR") {  // equivale a mantener BOOT: para cajas cerradas con acceso al USB
      if (web->boton()) { zumbador.aviso(Evento::Aceptada); Serial.println("TD OK vinculado"); }
      else Serial.println("TD ERR no hay vinculación pendiente");
    } else if (o == "BEEP") {  // prueba del zumbador: tensión fija y luego tono, medio segundo cada uno
      // TD BEEP: las cuatro melodías seguidas; TD BEEP <Hz>: una nota de 500 ms.
      int hz = atoi(nom.c_str());
      if (hz > 0) { pin_zumbador.tono(hz); delay(500); pin_zumbador.tono(0); }
      else for (int e = 0; e < 4; e++) {
        for (auto& n : Zumbador::melodia((Evento)e)) { pin_zumbador.tono(n.hz); delay(n.ms); pin_zumbador.tono(0); delay(25); }
        delay(600);
      }
      Serial.println("TD OK");
    } else if (o == "AUDIOS") {  // la misma lista que ve la web, con el motivo de los no válidos
      auto lista = medios.listar(almacen);  // analizar un audio nuevo tarda: la línea se escribe entera al final
      Serial.print("TD AUDIOS");
      for (auto& x : lista)
        Serial.printf(" %s:%u:%u:%d:%s", x.id.c_str(), x.bytes, x.ms, x.valido, x.motivo.c_str());
      Serial.println();
    } else if (o == "DIAG") {
      // La primera orden vuelve a preguntar al lector NFC y, si no estaba, a
      // la microSD; las siguientes solo leen el estado (y reintentan el lector
      // si se cayó), para ver en directo los falsos contactos al mover cables.
      if (nom == "FIN") { diag_hasta = 0; Serial.println("TD OK"); continue; }
      bool nuevo = !enDiagnostico();
      diag_hasta = millis() + 60000;
      if (!diag_hasta) diag_hasta = 1;
      JsonDocument d;
      {
        std::lock_guard<std::mutex> g(m_coord);
        if (nuevo || !sondeo.disponible()) hay_lector = sondeo.iniciar();  // sin esperas crecientes
        d["nfc"] = hay_lector && sondeo.disponible();
        d["nfc_version"] = String(pn532.version()) + "." + String(pn532.revision());
        d["nfc_fallos"] = sondeo.fallos();
        d["tarjeta"] = sondeo.uid();
      }
      if (nuevo) { medios.revisarSd(true); if (medios.sd()) medios.listar(almacen); }
      d["sd"] = medios.sd();
      if (medios.sd()) {
        uint8_t t = SD.cardType();
        d["sd_tipo"] = t == CARD_SDHC ? "SDHC/SDXC" : t == CARD_SD ? "SD" : t == CARD_MMC ? "MMC" : "desconocido";
        d["sd_mb"] = (uint32_t)(SD.cardSize() / (1024 * 1024));
      }
      d["boot"] = !digitalRead(PIN_BOTON);
      d["boton"] = !digitalRead(PIN_BOTON_EXTERNO);
      std::string js;
      serializeJson(d, js);
      Serial.printf("TD DIAG %s\n", js.c_str());
    } else if (o == "REBOOT") {
      Serial.println("TD OK");
      delay(100);
      ESP.restart();
    } else {
      Serial.println("TD ERR orden");
    }
  }
}

// ---------- Arranque ----------
void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  pinMode(PIN_ZUMBADOR, OUTPUT);
  pin_zumbador.tono(0);
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_BOTON_EXTERNO, INPUT_PULLUP);
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  delay(200);
  Serial.printf("\nTOCADISCOS %s\n", VERSION);
  if (!almacen.iniciar()) Serial.println("Sin LittleFS");
  uint32_t h_sd = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  medios.iniciarSd();
  Serial.printf("Heap 8 bits antes de la microSD %u, después %u\n", h_sd, heap_caps_get_free_size(MALLOC_CAP_8BIT));
  acceso = new Acceso(almacen, reloj);
  web = new Web(*acceso, almacen, servicios);
  enlace = new Enlace(radio, almacen, reloj);
  sesion = new SesionLocal(medios, *enlace, reloj);
  coord = new Coordinador(ejecutor, *sesion, zumbador, reloj);
  ejecutor.coord = coord;
  Coleccion c = web->cargar();
  lugares.cargar(c.echo);
  web->lugares(&lugares);
  enlace->compartido = [](const Direccion& d) { return lugares.btEnOtroLugar(aHex(d)); };
  aplicarLugar();
  zumbador.silenciar(!c.avisos);
  bus_nfc.spi = new SPIClass(VSPI);
  bus_nfc.spi->begin(18, 19, 23, -1);
  hay_lector = sondeo.iniciar();
  Serial.printf("NFC %d SD %d\n", hay_lector, medios.sd());
  WiFi.mode(WIFI_STA);  // inicia la pila TCP aunque falte wifi.json: la web la necesita
  bool cambio = false;
  bool red = conectarWifi(lugares, 15000, cambio);
  if (cambio) aplicarLugar();
  bool hora = red && sincronizarHora(10000);
  Serial.printf("Web %s hora %d\n", WiFi.localIP().toString().c_str(), hora);
  Serial.printf("Heap antes de Bluetooth %u bloque %u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  // Nombre Bluetooth: nombre.txt (una línea, hasta 30 bytes) o «Tocadiscos».
  std::string nombre_bt;
  if (!almacen.leer("nombre.txt", nombre_bt)) nombre_bt.clear();
  while (!nombre_bt.empty() && (unsigned char)nombre_bt.back() <= ' ') nombre_bt.pop_back();
  if (nombre_bt.empty() || nombre_bt.size() > 30 || nombre_bt.find('\n') != std::string::npos) nombre_bt = "Tocadiscos";
  radio.iniciar(sesion, nombre_bt);
  // Spotify y web en el núcleo 1: en el 0 están wifi y Bluetooth, y las
  // lecturas TLS desde una tarea del núcleo 0 no recibían respuesta.
  // Pilas medidas con /diag (pila_libre) durante TLS y audio: Spotify usa
  // 5 kB, web 3,5 kB y mp3 1,6 kB.
  xTaskCreatePinnedToCore(EjecutorPlaca::tarea, "spotify", 8192, &ejecutor, 1, &t_spotify, 1);
  xTaskCreatePinnedToCore(tareaWeb, "web", 6144, nullptr, 1, &t_web, 1);
  xTaskCreatePinnedToCore(tareaProductor, "mp3", 4096, nullptr, 2, &t_mp3, 1);
  Serial.printf("Heap %u min %u bloque %u\n", ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap());
}

void loop() {
  static uint32_t desde = 0, wifi_ok = 0, informe = 0;
  static bool pulsado = false;
  uint32_t ahora = millis();
  radio.entregar(*enlace);
  {
    std::lock_guard<std::mutex> g(m_coord);
    sesion->paso();
    coord->paso();
    if (hay_lector) {
      Sondeo::Cambio c = sondeo.paso();
      if (c.hay) Serial.printf("[%lu] Tarjeta %s\n", (unsigned long)millis(), c.uid.empty() ? "retirada" : c.uid.c_str());
      if (c.hay && !servicios.aprendiendo() && !enDiagnostico()) {
        if (c.uid.empty()) coord->retirada();
        else coord->tarjeta(c.uid);
      }
    }
  }
  // BOOT: 3 s con vinculación pendiente la confirma; pulsación breve alterna.
  // Ignorado los primeros 4 s: el reinicio por USB mueve DTR, cableado a GPIO0.
  if (enDiagnostico()) pulsado = false;  // TD DIAG: el botón solo se muestra
  else if (ahora > 4000 && (!digitalRead(PIN_BOTON) || !digitalRead(PIN_BOTON_EXTERNO))) {
    if (!pulsado) { pulsado = true; desde = ahora; }
    if (ahora - desde >= 2000 && acceso->pendiente()) {
      if (web->boton()) { zumbador.aviso(Evento::Aceptada); Serial.println("Navegador vinculado"); }
    }
  } else if (pulsado) {
    pulsado = false;
    uint32_t d = ahora - desde;
    // Mientras Spotify responde, o antes de 1,5 s desde la pulsación anterior,
    // pulsar no hace nada: así no se cancela ni se repite la orden.
    static uint32_t ultimo_boton = 0;
    if (d >= 50 && d < 1000 && !acceso->pendiente()) {
      std::lock_guard<std::mutex> g(m_coord);
      if (!coord->ocupado() && (!ultimo_boton || ahora - ultimo_boton >= 1500)) {
        if (coord->boton()) zumbador.aviso(Evento::Aceptada);
        ultimo_boton = millis();
      }
    }
  }
  zumbador.paso();
  if (ahora - wifi_ok > 30000) {
    wifi_ok = ahora;
    bool cambio = false;
    // Sin wifi se vuelven a buscar redes, pero no con audio de la placa: la
    // búsqueda ocupa la radio unos segundos.
    if (WiFi.status() != WL_CONNECTED) {
      if (sesion->estado() == EstadoLocal::Inactivo) {
        conectarWifi(lugares, 100, cambio);
        if (cambio) aplicarLugar();
      }
    } else if (!horaValida()) sincronizarHora(100);
  }
  uint32_t h = ESP.getFreeHeap();
  if (h < heap_minimo) heap_minimo = h;
  if (ahora - informe > 60000) {
    informe = ahora;
    Serial.printf("Estado heap %u (8 bits %u) min %u local %s %u ms faltas %u bt %d\n", h, heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  ESP.getMinFreeHeap(), nombre(sesion->estado()), sesion->msEnviados(), sesion->faltas(), (int)enlace->estado());
  }
  consola();
  delay(5);
}
