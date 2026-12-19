#include "lugares.h"
#include <ArduinoJson.h>
#include <algorithm>

namespace td {

static bool sinControl(const std::string& s) {
  for (unsigned char c : s) if (c < 32 || c == 127) return false;
  return true;
}

bool nombreLugarValido(const std::string& n) {
  return !n.empty() && n.size() <= 32 && sinControl(n) && n.find_first_not_of(' ') != std::string::npos;
}

Lugar* Lugares::buscar(const std::string& id) {
  for (auto& l : l_) if (l.id == id) return &l;
  return nullptr;
}

const Lugar* Lugares::buscar(const std::string& id) const {
  for (auto& l : l_) if (l.id == id) return &l;
  return nullptr;
}

bool Lugares::guardar() {
  JsonDocument d;
  d["actual"] = actual_;
  JsonArray a = d["lugares"].to<JsonArray>();
  for (auto& l : l_) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = l.id;
    o["nombre"] = l.nombre;
    o["echo"] = l.echo;
    JsonArray r = o["redes"].to<JsonArray>();
    for (auto& s : l.redes) r.add(s);
  }
  std::string s;
  serializeJson(d, s);
  return a_.escribir("lugares.json", s);
}

bool Lugares::guardarRedes() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (auto& r : redes_) {
    JsonArray x = a.add<JsonArray>();
    x.add(r.ssid);
    x.add(r.clave);
  }
  std::string s;
  serializeJson(d, s);
  return a_.escribir("wifi.json", s);
}

void Lugares::pasarAlActual(const std::string& suelto, const std::string& destino) {
  std::string s;
  if (!a_.leer(suelto, s)) return;
  if (a_.escribir(destino, s)) a_.borrar(suelto);
}

void Lugares::cargar(const std::string& echo_coleccion) {
  std::lock_guard<std::mutex> g(m_);
  l_.clear();
  redes_.clear();
  actual_.clear();
  bool cambio = false;
  std::string s;
  JsonDocument d;
  if (a_.leer("lugares.json", s) && !deserializeJson(d, s)) {
    for (JsonVariantConst o : d["lugares"].as<JsonArrayConst>()) {
      Lugar l;
      l.id = o["id"] | "";
      l.nombre = o["nombre"] | "";
      l.echo = o["echo"] | "";
      for (JsonVariantConst r : o["redes"].as<JsonArrayConst>()) if (r.is<const char*>()) l.redes.push_back(r.as<const char*>());
      if (!l.id.empty() && l.id.size() <= 8 && !buscar(l.id) && l_.size() < MAX_LUGARES) l_.push_back(l);
    }
    actual_ = d["actual"] | "";
  }
  if (l_.empty()) {  // primera vez: todo lo que había es de casa
    l_.push_back({"casa", "Casa", echo_coleccion, {}});
    cambio = true;
  }
  if (!buscar(actual_)) { actual_ = l_[0].id; cambio = true; }
  // Redes. Formato antiguo: ["ssid", "clave"].
  d.clear();
  bool antiguo = false;
  if (a_.leer("wifi.json", s) && !deserializeJson(d, s)) {
    JsonArrayConst a = d.as<JsonArrayConst>();
    if (a.size() >= 1 && a[0].is<const char*>()) {
      redes_.push_back({a[0].as<const char*>(), a[1] | ""});
      antiguo = true;
    } else {
      for (JsonVariantConst r : a)
        if (r[0].is<const char*>() && redes_.size() < MAX_LUGARES * MAX_REDES) redes_.push_back({r[0].as<const char*>(), r[1] | ""});
    }
  }
  // Una red sin lugar (recién puesta por USB) pasa al actual.
  for (auto& r : redes_) {
    bool tiene = false;
    for (auto& l : l_) tiene = tiene || std::count(l.redes.begin(), l.redes.end(), r.ssid);
    Lugar* a = buscar(actual_);
    if (!tiene && a->redes.size() < MAX_REDES) { a->redes.push_back(r.ssid); cambio = true; }
  }
  if (antiguo) guardarRedes();
  pasarAlActual("auth.json", archivoAuth(actual_));
  pasarAlActual("bt.json", archivoBt(actual_));
  if (cambio) guardar();
}

std::vector<Lugar> Lugares::todos() const {
  std::lock_guard<std::mutex> g(m_);
  return l_;
}

bool Lugares::actual(Lugar& l) const {
  std::lock_guard<std::mutex> g(m_);
  const Lugar* p = buscar(actual_);
  if (!p) return false;
  l = *p;
  return true;
}

std::string Lugares::idActual() const {
  std::lock_guard<std::mutex> g(m_);
  return actual_;
}

std::vector<Red> Lugares::redes() const {
  std::lock_guard<std::mutex> g(m_);
  return redes_;
}

bool Lugares::existe(const std::string& id) const {
  std::lock_guard<std::mutex> g(m_);
  return buscar(id) != nullptr;
}

bool Lugares::elegir(const std::vector<std::string>& visibles, Red& red, bool& cambio) {
  std::lock_guard<std::mutex> g(m_);
  cambio = false;
  for (auto& v : visibles) {
    for (auto& r : redes_) {
      if (r.ssid != v) continue;
      for (auto& l : l_) {
        if (!std::count(l.redes.begin(), l.redes.end(), v)) continue;
        red = r;
        if (l.id != actual_) {
          actual_ = l.id;
          cambio = true;
          guardar();
        }
        return true;
      }
    }
  }
  return false;
}

bool Lugares::crear(const std::string& nombre, std::string& id, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  if (!nombreLugarValido(nombre)) { error = "Escribe un nombre de hasta 32 caracteres"; return false; }
  if (l_.size() >= MAX_LUGARES) { error = "Caben 4 lugares"; return false; }
  for (int n = 2;; n++) {
    id = "l" + std::to_string(n);
    if (!buscar(id)) break;
  }
  l_.push_back({id, nombre, "", {}});
  if (!guardar()) { l_.pop_back(); error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::renombrar(const std::string& id, const std::string& nombre, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  Lugar* l = buscar(id);
  if (!l) { error = "Ese lugar no existe"; return false; }
  if (!nombreLugarValido(nombre)) { error = "Escribe un nombre de hasta 32 caracteres"; return false; }
  l->nombre = nombre;
  if (!guardar()) { error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::borrar(const std::string& id, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  Lugar* l = buscar(id);
  if (!l) { error = "Ese lugar no existe"; return false; }
  if (id == actual_) { error = "La placa está ahora en este lugar. Bórralo desde otro."; return false; }
  for (auto& s : l->redes)
    redes_.erase(std::remove_if(redes_.begin(), redes_.end(), [&](const Red& r) { return r.ssid == s; }), redes_.end());
  l_.erase(l_.begin() + (l - l_.data()));
  a_.borrar(archivoAuth(id));
  a_.borrar(archivoBt(id));
  if (!guardarRedes() || !guardar()) { error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::ponerRed(const std::string& id, const std::string& ssid, const std::string& clave, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  Lugar* l = buscar(id);
  if (!l) { error = "Ese lugar no existe"; return false; }
  if (ssid.empty() || ssid.size() > 32 || !sinControl(ssid)) { error = "El nombre del wifi tiene hasta 32 caracteres"; return false; }
  if ((!clave.empty() && clave.size() < 8) || clave.size() > 63 || !sinControl(clave)) {
    error = "La clave del wifi tiene entre 8 y 63 caracteres";
    return false;
  }
  for (auto& o : l_)
    if (o.id != id && std::count(o.redes.begin(), o.redes.end(), ssid)) { error = "Ese wifi ya es de " + o.nombre; return false; }
  bool nueva = !std::count(l->redes.begin(), l->redes.end(), ssid);
  if (nueva && l->redes.size() >= MAX_REDES) { error = "Caben 4 redes por lugar"; return false; }
  bool hay = false;
  for (auto& r : redes_) if (r.ssid == ssid) { r.clave = clave; hay = true; }
  if (!hay) redes_.push_back({ssid, clave});
  if (nueva) l->redes.push_back(ssid);
  if (!guardarRedes() || !guardar()) { error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::quitarRed(const std::string& id, const std::string& ssid, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  Lugar* l = buscar(id);
  if (!l || !std::count(l->redes.begin(), l->redes.end(), ssid)) { error = "Ese wifi no está en el lugar"; return false; }
  l->redes.erase(std::remove(l->redes.begin(), l->redes.end(), ssid), l->redes.end());
  redes_.erase(std::remove_if(redes_.begin(), redes_.end(), [&](const Red& r) { return r.ssid == ssid; }), redes_.end());
  if (!guardarRedes() || !guardar()) { error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::ponerEcho(const std::string& id, const std::string& echo, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  Lugar* l = buscar(id);
  if (!l) { error = "Ese lugar no existe"; return false; }
  if (echo.empty() || echo.size() > 64 || !sinControl(echo)) { error = "Elige un altavoz"; return false; }
  l->echo = echo;
  if (!guardar()) { error = "No se pudo guardar"; return false; }
  return true;
}

bool Lugares::olvidarSpotify(const std::string& id, std::string& error) {
  std::lock_guard<std::mutex> g(m_);
  if (!buscar(id)) { error = "Ese lugar no existe"; return false; }
  a_.borrar(archivoAuth(id));
  return true;
}

bool Lugares::btEnOtroLugar(const std::string& hex) const {
  std::lock_guard<std::mutex> g(m_);
  for (auto& l : l_) {
    if (l.id == actual_) continue;
    std::string s;
    JsonDocument d;
    if (a_.leer(archivoBt(l.id), s) && !deserializeJson(d, s) && std::string(d["addr"] | "") == hex) return true;
  }
  return false;
}

std::string Lugares::resumen() const {
  std::lock_guard<std::mutex> g(m_);
  JsonDocument d;
  d["actual"] = actual_;
  std::string cliente;
  JsonArray a = d["lugares"].to<JsonArray>();
  for (auto& l : l_) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = l.id;
    o["nombre"] = l.nombre;
    o["echo"] = l.echo;
    JsonArray r = o["redes"].to<JsonArray>();
    for (auto& s : l.redes) r.add(s);
    std::string s;
    JsonDocument x;
    bool cuenta = a_.leer(archivoAuth(l.id), s) && !deserializeJson(x, s) && x[1].is<const char*>();
    o["spotify"] = cuenta;
    if (cuenta && cliente.empty()) cliente = x[0] | "";
    x.clear();
    o["bt"] = a_.leer(archivoBt(l.id), s) && !deserializeJson(x, s) ? std::string(x["name"] | "Altavoz") : std::string();
  }
  d["cliente"] = cliente;  // el ID de la aplicación de Spotify no es secreto
  std::string s;
  serializeJson(d, s);
  return s;
}

}  // namespace td
