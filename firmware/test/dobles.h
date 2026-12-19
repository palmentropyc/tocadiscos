// Dobles deterministas del hardware y de la red. Sin credenciales reales.
#pragma once
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <ArduinoJson.h>
#include "nucleo/coordinador.h"
#include "nucleo/enlace.h"
#include "nucleo/pn532.h"

namespace td {

struct RelojFalso : Reloj {
  uint32_t t = 1000;
  uint32_t ms() override { return t; }
  void dormir(uint32_t d) override { t += d; }
};

struct AlmacenFalso : Almacen {
  std::map<std::string, std::string> f;
  bool cortar = false;  // simula corte de luz: la escritura no llega a renombrar
  int escrituras = 0;
  bool leer(const std::string& n, std::string& d) override {
    auto i = f.find(n);
    if (i == f.end()) return false;
    d = i->second;
    return true;
  }
  bool escribir(const std::string& n, const std::string& d) override {
    escrituras++;
    f[n + ".new"] = d.substr(0, d.size() / 2);
    if (cortar) return false;
    f[n] = d;
    f.erase(n + ".new");
    return true;
  }
  bool borrar(const std::string& n) override { return f.erase(n) > 0; }
};

struct PinFalso : Pin {
  std::vector<std::pair<uint32_t, uint16_t>> cambios;  // ms, Hz (0 = silencio)
  Reloj& r;
  explicit PinFalso(Reloj& reloj) : r(reloj) {}
  void tono(uint16_t hz) override { cambios.push_back({r.ms(), hz}); }
  int pulsos() const { int n = 0; for (auto& c : cambios) n += c.second > 0; return n; }
};

struct AvisosFalsos : Avisador {
  std::vector<Evento> e;
  void aviso(Evento x) override { e.push_back(x); }
  int cuenta(Evento x) const { int n = 0; for (auto y : e) n += y == x; return n; }
};

// Spotify con estado: dispositivos, reproducción, tokens y fallos inyectables.
struct SpotifySimulado : Http {
  struct Disp { std::string id, name; bool restricted = false; };
  std::vector<Disp> devices{{"echo1", "Echo Dot Salón"}, {"movil", "Móvil"}};
  std::string device, uri, context, artista = "spotify:artist:autor1";
  bool playing = false, offset_malo = false;
  long progress = 0, duration = 200000;
  bool red = true, rotar = false, caducar = false;
  int fallo_play = 0;       // código a devolver en PUT play
  bool ignorar_play = false;  // acepta pero no cambia el estado
  int token_n = 0;
  std::string token = "";
  std::vector<std::string> log;
  std::function<void()> antes_put;  // para simular cambios durante la petición
  RespuestaHttp pedir(const char* host, const char* metodo, const std::string& ruta, const std::string& tok,
                      const std::string& cuerpo, const char*) override {
    log.push_back(std::string(metodo) + " " + ruta);
    if (!red) return {0, ""};
    if (std::string(host) == "accounts.spotify.com") {
      if (cuerpo.find("grant_type=authorization_code") != std::string::npos) {  // acceso desde el móvil
        if (cuerpo.find("code=bueno&") == std::string::npos || cuerpo.find("code_verifier=") == std::string::npos) return {400, ""};
        token = "tok" + std::to_string(++token_n);
        return {200, "{\"access_token\":\"" + token + "\",\"refresh_token\":\"refresco-movil\"}"};
      }
      if (cuerpo.find("refresh_token=") == std::string::npos) return {400, ""};
      token = "tok" + std::to_string(++token_n);
      std::string extra = rotar ? ",\"refresh_token\":\"rotado" + std::to_string(token_n) + "\"" : "";
      return {200, "{\"access_token\":\"" + token + "\",\"token_type\":\"Bearer\"" + extra + "}"};
    }
    if (tok != token || caducar) { caducar = false; token.clear(); return {401, ""}; }
    if (ruta == "/v1/me/player/devices") {
      JsonDocument d;
      for (auto& x : devices) {
        JsonObject o = d["devices"].add<JsonObject>();
        o["id"] = x.id; o["name"] = x.name; o["is_restricted"] = x.restricted; o["volume_percent"] = 30;
      }
      std::string s; serializeJson(d, s); return {200, s};
    }
    if (ruta == "/v1/me/player") {
      if (device.empty()) return {204, ""};
      JsonDocument d;
      d["device"]["id"] = device; d["device"]["name"] = "x";
      d["is_playing"] = playing; d["progress_ms"] = progress; d["item"]["duration_ms"] = duration;
      if (!context.empty()) d["context"]["uri"] = context;
      d["item"]["uri"] = uri; d["item"]["type"] = "track"; d["item"]["id"] = uri.size() > 14 ? uri.substr(14) : "";
      d["item"]["name"] = "Canción"; d["item"]["artists"][0]["name"] = "A"; d["item"]["artists"][0]["uri"] = artista; d["item"]["artists"][1]["name"] = "B";
      d["item"]["album"]["images"][0]["url"] = std::string(3000, 'x');  // respuesta grande, se filtra
      std::string s; serializeJson(d, s); return {200, s};
    }
    if (antes_put) antes_put();
    size_t q = ruta.find("?device_id=");
    std::string dev = q == std::string::npos ? "" : ruta.substr(q + 11);
    bool existe = false;
    for (auto& x : devices) existe = existe || x.id == dev;
    if (!existe) return {404, ""};
    if (ruta.rfind("/v1/me/player/play", 0) == 0) {
      if (fallo_play) return {fallo_play, ""};
      if (ignorar_play) return {204, ""};
      if (cuerpo.empty()) { device = dev; playing = true; return {204, ""}; }  // sin cuerpo: reanuda
      JsonDocument b; deserializeJson(b, cuerpo);
      if (b["context_uri"].is<const char*>()) {  // lista o álbum
        if (offset_malo && b["offset"]["uri"].is<const char*>()) return {404, ""};
        context = b["context_uri"] | "";
        uri = b["offset"]["uri"] | "spotify:track:primeradelalista00000";
      } else {
        context.clear();
        uri = b["uris"][0] | "";
      }
      device = dev; progress = b["position_ms"] | 0; playing = true;
      return {204, ""};
    }
    if (ruta.rfind("/v1/me/player/pause", 0) == 0) { playing = false; return {204, ""}; }
    return {404, ""};
  }
  int puts() const { int n = 0; for (auto& l : log) n += l.rfind("PUT", 0) == 0; return n; }
};

// Ejecutor manual: las órdenes esperan hasta que la prueba las completa.
struct EjecutorManual : Ejecutor {
  Spotify* sp = nullptr;
  std::function<bool(uint32_t)> vigente;
  std::deque<Orden> pendientes;
  std::deque<std::pair<uint32_t, Resultado>> hechos;
  bool inmediato = false;
  void encargar(const Orden& o) override {
    pendientes.push_back(o);
    if (inmediato) completar();
  }
  bool completar() {
    if (pendientes.empty()) return false;
    Orden o = pendientes.front();
    pendientes.pop_front();
    uint32_t g = o.gen;
    Resultado r = sp->accion(o.uri, o.modo, o.destino, o.esperas, [&, g] { return !vigente || vigente(g); });
    hechos.push_back({o.gen, r});
    return true;
  }
  bool recoger(uint32_t& gen, Resultado& r) override {
    if (hechos.empty()) return false;
    gen = hechos.front().first;
    r = hechos.front().second;
    hechos.pop_front();
    return true;
  }
};

struct RadioFalsa : RadioBt {
  std::vector<std::string> log;
  bool rechazar = false;
  void conectarLog(const char* s) { log.push_back(s); }
  bool conectar(const Direccion& d) override { log.push_back("conectar " + aHex(d)); return !rechazar; }
  void desconectar() override { log.push_back("desconectar"); }
  void explorar(bool a) override { log.push_back(a ? "explorar" : "parar"); }
  void olvidarVinculo(const Direccion& d) override { log.push_back("olvidar " + aHex(d)); }
  int cuenta(const std::string& p) const { int n = 0; for (auto& l : log) n += l.rfind(p, 0) == 0; return n; }
};

struct LocalFalsa : FuenteLocal {
  EstadoLocal e = EstadoLocal::Inactivo;
  std::string i, m;
  std::vector<std::string> log;
  bool fallar = false;
  bool iniciar(const std::string& id, int) override {
    log.push_back("iniciar " + id);
    i = id;
    if (fallar) { e = EstadoLocal::Error; m = "Audio no encontrado"; return false; }
    e = EstadoLocal::Conectando;
    return true;
  }
  void pausar() override { log.push_back("pausar"); if (e == EstadoLocal::Sonando || e == EstadoLocal::Conectando) e = EstadoLocal::Pausado; }
  void reanudar() override { log.push_back("reanudar"); if (e == EstadoLocal::Pausado) e = EstadoLocal::Sonando; }
  void parar() override { log.push_back("parar"); e = EstadoLocal::Inactivo; }
  EstadoLocal estado() const override { return e; }
  const std::string& id() const override { return i; }
  const std::string& motivo() const override { return m; }
};

struct ArchivoDisco : Bloques {
  FILE* f;
  size_t n, limite;
  bool fallo_lectura = false;
  size_t leidos = 0;
  ArchivoDisco(FILE* a, size_t lim) : f(a), limite(lim) {
    fseek(f, 0, SEEK_END);
    n = (size_t)ftell(f);
    if (limite < n) n = limite;
    fseek(f, 0, SEEK_SET);
  }
  ~ArchivoDisco() { fclose(f); }
  size_t leer(uint8_t* d, size_t k) override {
    if (fallo_lectura && leidos > 20000) return 0;
    if (leidos + k > n) k = n - leidos;
    size_t r = fread(d, 1, k, f);
    leidos += r;
    return r;
  }
  size_t tamano() override { return n; }
  bool error() override { return fallo_lectura && leidos > 20000; }
};

struct MediosDisco : Medios {
  std::map<std::string, std::string> rutas;
  std::map<std::string, size_t> truncar;
  int abiertos = 0;
  bool fallo_lectura = false;
  Bloques* abrir(const std::string& id) override {
    auto i = rutas.find(id);
    if (i == rutas.end()) return nullptr;
    FILE* f = fopen(i->second.c_str(), "rb");
    if (!f) return nullptr;
    abiertos++;
    auto* a = new ArchivoDisco(f, truncar.count(id) ? truncar[id] : (size_t)-1);
    a->fallo_lectura = fallo_lectura;
    return a;
  }
  void cerrar(Bloques* b) override { abiertos--; delete b; }
};

inline std::string raiz(const char* rel) { return std::string(TD_RAIZ) + "/" + rel; }

}  // namespace td
