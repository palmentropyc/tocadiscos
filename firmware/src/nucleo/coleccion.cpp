#include "coleccion.h"
#include "sha256.h"
#include <ArduinoJson.h>
#include <set>

namespace td {
namespace {

size_t puntos(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
  return n;
}

std::string recortar(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool texto(JsonVariantConst v, size_t maximo, std::string& salida, std::string& error) {
  if (v.isNull()) { salida = ""; return true; }
  if (!v.is<const char*>()) { error = "Texto demasiado largo o incorrecto"; return false; }
  std::string s = v.as<const char*>();
  if (puntos(s) > maximo) { error = "Texto demasiado largo o incorrecto"; return false; }
  for (unsigned char c : s) if (c < 32) { error = "Texto demasiado largo o incorrecto"; return false; }
  salida = recortar(s);
  return true;
}

bool alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

}  // namespace

bool idLocalValido(const std::string& id) {
  if (id.empty() || id.size() > 32) return false;
  for (char c : id) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '-' || c == '_')) return false;
  return true;
}

const Tarjeta* Coleccion::porUid(const std::string& uid) const {
  if (uid.empty()) return nullptr;
  for (auto& t : cards) if (t.uid == uid) return &t;
  return nullptr;
}

const Tarjeta* Coleccion::porClave(const std::string& src, const std::string& id) const {
  for (auto& t : cards) if (t.src == src && t.id == id) return &t;
  return nullptr;
}

bool desdeJson(const std::string& json, Coleccion& salida, std::string& error) {
  if (json.size() > MAX_CONFIG) { error = "El archivo supera 18 kB"; return false; }
  JsonDocument doc;
  if (deserializeJson(doc, json, DeserializationOption::NestingLimit(4))) { error = "Formato incorrecto"; return false; }
  JsonObjectConst o = doc.as<JsonObjectConst>();
  if (o.isNull()) { error = "Formato incorrecto"; return false; }
  int version = o["v"] | 1;
  if (version != 1 && version != 2) { error = "Versión de colección desconocida"; return false; }
  Coleccion c;
  if (!texto(o["echo"], 64, c.echo, error)) return false;
  JsonArrayConst cards = o["cards"].as<JsonArrayConst>();
  if (c.echo.empty() || cards.isNull() || cards.size() > MAX_TARJETAS) {
    error = "Elige un altavoz y usa hasta 60 tarjetas";
    return false;
  }
  if (!o["avisos"].isNull()) {
    if (!o["avisos"].is<bool>()) { error = "Formato incorrecto"; return false; }
    c.avisos = o["avisos"].as<bool>();
  }
  if (!o["ganancia"].isNull()) {
    if (!o["ganancia"].is<int>() || o["ganancia"].as<int>() < 10 || o["ganancia"].as<int>() > 100) {
      error = "La ganancia debe estar entre 10 y 100";
      return false;
    }
    c.ganancia = o["ganancia"].as<int>();
  }
  if (!o["al_retirar"].isNull()) {
    std::string m = o["al_retirar"] | "";
    if (m != "pausa" && m != "entera" && m != "bloqueo") { error = "Opción de retirada desconocida"; return false; }
    c.al_retirar = m;
  }
  if (!o["boton"].isNull()) {
    std::string m = o["boton"] | "";
    if (m != "seguir" && m != "azar" && m != "alternar" && m != "nada") { error = "Opción del botón desconocida"; return false; }
    c.boton = m;
  }
  std::set<std::string> usados, contenidos;
  for (JsonVariantConst v : cards) {
    JsonObjectConst t = v.as<JsonObjectConst>();
    if (t.isNull()) { error = "Tarjeta incorrecta"; return false; }
    Tarjeta n;
    if (!texto(t["src"], 10, n.src, error)) return false;
    if (n.src.empty()) n.src = "spotify";
    if (n.src != "spotify" && n.src != "local") { error = "Fuente desconocida"; return false; }
    if (!texto(t["uid"], 20, n.uid, error)) return false;
    for (auto& ch : n.uid) if (ch >= 'a' && ch <= 'f') ch -= 32;
    if (!n.uid.empty()) {
      bool hexa = true;
      for (char ch : n.uid) if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F'))) hexa = false;
      if ((n.uid.size() != 8 && n.uid.size() != 14 && n.uid.size() != 20) || !hexa) {
        error = "Identificador NFC incorrecto";
        return false;
      }
      if (!usados.insert(n.uid).second) { error = "Esa tarjeta ya está asignada"; return false; }
    }
    if (!texto(t["id"], 32, n.id, error) || !texto(t["title"], 80, n.title, error) || !texto(t["artist"], 70, n.artist, error))
      return false;
    if (n.title.empty()) { error = "Revisa el título y el enlace de Spotify"; return false; }
    if (!texto(t["tipo"], 10, n.tipo, error)) return false;
    if (n.tipo.empty() || n.local()) n.tipo = "track";
    if (n.tipo != "track" && n.tipo != "playlist" && n.tipo != "album") { error = "Tipo de Spotify desconocido"; return false; }
    if (n.local()) {
      if (!idLocalValido(n.id)) { error = "Elige un audio de la placa"; return false; }
    } else {
      bool ok = n.id.size() == 22;
      for (char ch : n.id) ok = ok && alnum(ch);
      if (!ok) { error = "Revisa el título y el enlace de Spotify"; return false; }
    }
    if (!contenidos.insert(n.clave()).second) { error = "Ese contenido ya tiene ficha"; return false; }
    c.cards.push_back(n);
  }
  salida = c;
  return true;
}

std::string aJson(const Coleccion& c) {
  JsonDocument doc;
  doc["v"] = 2;
  doc["echo"] = c.echo;
  doc["avisos"] = c.avisos;
  doc["ganancia"] = c.ganancia;
  doc["al_retirar"] = c.al_retirar;
  doc["boton"] = c.boton;
  JsonArray a = doc["cards"].to<JsonArray>();
  for (auto& t : c.cards) {
    JsonObject o = a.add<JsonObject>();
    o["src"] = t.src;
    o["id"] = t.id;
    if (t.tipo != "track") o["tipo"] = t.tipo;  // sin el campo, canción (formato anterior)
    o["title"] = t.title;
    o["artist"] = t.artist;
    o["uid"] = t.uid;
  }
  std::string s;
  serializeJson(doc, s);
  return s;
}

std::string revision(const Coleccion& c) { return sha256hex(aJson(c)).substr(0, 16); }

Coleccion porDefecto() {
  Coleccion c;
  c.echo = "Echo Dot Salón";
  c.cards.push_back({"spotify", "2ARuQCjfOMW878sfb6yYty", "Doble Vida", "Joaquín Sabina", ""});
  return c;
}

}  // namespace td
