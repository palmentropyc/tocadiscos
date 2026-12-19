#include "acceso.h"
#include "sha256.h"
#include <ArduinoJson.h>
#include <algorithm>

namespace td {

Acceso::Acceso(Almacen& almacen, Reloj& reloj) : almacen_(almacen), reloj_(reloj) {
  std::string s;
  JsonDocument doc;
  if (almacen_.leer("vinculos.json", s) && !deserializeJson(doc, s)) {
    for (JsonVariantConst v : doc.as<JsonArrayConst>()) {
      std::string h = v | "";
      if (h.size() == 64) claves_.push_back(h);
    }
  }
}

std::string Acceso::huella(const std::string& clave) {
  if (clave.size() != 48) return "";
  for (char c : clave) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return "";
  return sha256hex(clave);
}

bool Acceso::vinculada(const std::string& h) const {
  return !h.empty() && std::find(claves_.begin(), claves_.end(), h) != claves_.end();
}

bool Acceso::pendiente() {
  if (!pend_.empty() && diferencia(reloj_.ms(), inicio_) > 60000) pend_.clear();
  return !pend_.empty();
}

bool Acceso::solicitar(const std::string& h, std::string& error) {
  if (h.empty()) { error = "Clave no válida"; return false; }
  if (pendiente() && pend_ != h) { error = "Hay otra vinculación pendiente. Espera un minuto."; return false; }
  pend_ = h;
  inicio_ = reloj_.ms();
  return true;
}

void Acceso::confirmar() {
  if (!pendiente()) return;
  claves_.push_back(pend_);
  if (claves_.size() > 6) claves_.erase(claves_.begin(), claves_.end() - 6);
  pend_.clear();
  guardar();
}

void Acceso::olvidar() {
  claves_.clear();
  pend_.clear();
  guardar();
}

void Acceso::guardar() {
  JsonDocument doc;
  JsonArray a = doc.to<JsonArray>();
  for (auto& k : claves_) a.add(k);
  std::string s;
  serializeJson(doc, s);
  almacen_.escribir("vinculos.json", s);
}

}  // namespace td
