#include "web.h"
#include <ArduinoJson.h>
#include <set>

namespace td {

Respuesta error(int codigo, const std::string& mensaje) {
  JsonDocument d;
  d["error"] = mensaje.substr(0, 140);
  Respuesta r;
  r.codigo = codigo;
  serializeJson(d, r.json);
  return r;
}

static Respuesta ok(const JsonDocument& d) {
  Respuesta r;
  serializeJson(d, r.json);
  return r;
}

Coleccion Web::cargar() {
  std::string s, e;
  Coleccion c;
  if (almacen_.leer("cards.json", s) && desdeJson(s, c, e)) return c;
  return porDefecto();
}

bool Web::comun(const Peticion& p, std::string& huella, Respuesta& r) {
  std::string host = p.cabecera("host");
  for (auto& ch : host) ch = (char)tolower(ch);
  std::string nombre = host.substr(0, host.find(':'));
  if (nombre != "tocadiscos.local" && nombre != s_.ip()) { r = error(403, "Host no permitido"); return false; }
  std::string origen = p.cabecera("origin");
  if (p.metodo != "POST" || (!origen.empty() && origen != "http://" + host)) { r = error(404, ""); r.json = "{}"; return false; }
  huella = Acceso::huella(p.cabecera("x-mando"));
  if (huella.empty()) { r = error(403, "Falta vinculación"); return false; }
  return true;
}

Respuesta Web::atender(const Peticion& p) {
  Respuesta r;
  std::string host = p.cabecera("host");
  for (auto& ch : host) ch = (char)tolower(ch);
  std::string nombre = host.substr(0, host.find(':'));
  if (nombre != "tocadiscos.local" && nombre != s_.ip()) return error(403, "Host no permitido");
  if (p.metodo == "GET" && p.ruta == "/") { r.pagina = true; return r; }
  if (p.cabecera("content-type") != "application/json") { r.codigo = 404; r.json = "{}"; return r; }
  std::string h;
  if (!comun(p, h, r)) return r;
  if (p.ruta == "/pair") {
    if (!acceso_.vinculada(h)) {
      std::string e;
      if (!acceso_.solicitar(h, e)) return error(400, e);
    }
    JsonDocument d;
    d["ok"] = acceso_.vinculada(h);
    return ok(d);
  }
  if (p.ruta == "/status") {
    JsonDocument d;
    d["ok"] = acceso_.vinculada(h);
    return ok(d);
  }
  if (!acceso_.vinculada(h)) return error(403, "Vuelve a vincular el navegador");
  if (p.cuerpo.empty() || p.cuerpo.size() > MAX_CONFIG) return error(413, "El archivo supera 18 kB");
  if (p.ruta == "/forget") {
    acceso_.olvidar();
    r.json = "{}";
    return r;
  }
  return ruta(p.ruta, p.cuerpo);
}

bool Web::permitirSubida(const Peticion& p, std::string& id, Respuesta& r) {
  std::string h;
  if (!comun(p, h, r)) return false;
  if (!acceso_.vinculada(h)) { r = error(403, "Vuelve a vincular el navegador"); return false; }
  if (p.cabecera("content-type").rfind("multipart/form-data", 0) != 0) { r = error(415, "Sube un archivo MP3"); return false; }
  size_t q = p.ruta.find("?id=");
  id = q == std::string::npos ? "" : p.ruta.substr(q + 4);
  if (p.ruta.compare(0, 7, "/upload") || !idLocalValido(id)) {
    r = error(400, "Nombre no válido: usa minúsculas, números, - o _ (hasta 32)");
    return false;
  }
  long n = atol(p.cabecera("content-length").c_str());
  if (n <= 0) { r = error(411, "Falta el tamaño del archivo"); return false; }
  if ((size_t)n > MAX_SUBIDA) { r = error(413, "El audio supera 6 MB"); return false; }
  if ((uint32_t)n + 16384 > s_.espacioLibre()) { r = error(507, "No queda espacio en la placa"); return false; }
  return true;
}

Respuesta Web::info() {
  Coleccion c = cargar();
  JsonDocument d, col;
  deserializeJson(col, aJson(c));
  d["data"] = col;
  d["rev"] = revision(c);
  Lugar l;
  if (lugares_ && lugares_->actual(l)) {
    d["lugar"] = l.nombre;
    d["data"]["echo"] = l.echo;  // el Echo de Spotify es del lugar
  }
  d["reader"] = s_.lector();
  d["last"] = s_.ultimoUid();
  return ok(d);
}

Respuesta Web::ruta(const std::string& ruta, const std::string& cuerpo) {
  JsonDocument o;
  if (deserializeJson(o, cuerpo, DeserializationOption::NestingLimit(5)) || !o.is<JsonObject>()) return error(400, "Formato incorrecto");
  JsonDocument d;
  std::string e;
  if (ruta == "/info") return info();
  if (ruta == "/save") {
    std::string datos;
    serializeJson(o["data"], datos);
    Coleccion c;
    if (!desdeJson(datos, c, e)) return error(400, e);
    if (revision(cargar()) != std::string(o["rev"] | "")) return error(400, "Colección modificada. Recarga la página.");
    if (!almacen_.escribir("cards.json", aJson(c))) return error(503, "No se pudo guardar");
    s_.aprender(false);
    s_.coleccionGuardada(c);
    return info();
  }
  if (ruta == "/scan") {
    if (o["start"] | false) s_.aprender(true);
    if (o["stop"] | false) s_.aprender(false);
    d["reader"] = s_.lector();
    d["uid"] = s_.ultimoUid();
    d["learning"] = s_.aprendiendo();
    return ok(d);
  }
  if (ruta == "/devices") {
    std::vector<std::string> n;
    if (!s_.dispositivos(n, e)) return error(503, e.rfind("Espera", 0) == 0 ? e : "No se pudo completar. Comprueba el wifi y Spotify.");
    JsonArray a = d["devices"].to<JsonArray>();
    for (auto& x : n) a.add(x);
    return ok(d);
  }
  if (ruta == "/current") {
    Actual a;
    if (!s_.actual(a, e)) {
      bool claro = e.rfind("Pon ", 0) == 0 || e.rfind("Espera", 0) == 0;
      return error(e.rfind("Pon ", 0) == 0 ? 400 : 503, claro ? e : "No se pudo completar. Comprueba el wifi y Spotify.");
    }
    d["id"] = a.id;
    d["title"] = a.title;
    d["artist"] = a.artist;
    d["playing"] = a.playing;
    return ok(d);
  }
  if (ruta == "/toggle") {
    Coleccion c = cargar();
    const Tarjeta* t = c.porClave(o["src"] | "spotify", o["id"] | "");
    if (!t) return error(400, "Guarda la canción primero.");
    Resultado r = s_.alternar(*t);
    if (r.r == Res::Sonando || r.r == Res::Pausado || r.r == Res::Nada) {
      d["playing"] = r.r == Res::Sonando;
      return ok(d);
    }
    if (r.r == Res::Bloqueada || r.r == Res::SinConfirmar) return error(400, "Otra reproducción activa o Spotify sin confirmar.");
    return error(503, r.motivo.empty() ? "No se pudo completar. Comprueba el wifi y Spotify." : r.motivo);
  }
  if (ruta == "/audios") {
    Coleccion c = cargar();
    std::set<std::string> hay;
    JsonArray a = d["audios"].to<JsonArray>();
    for (auto& x : s_.audios()) {
      hay.insert(x.id);
      JsonObject j = a.add<JsonObject>();
      j["id"] = x.id;
      j["bytes"] = x.bytes;
      j["ms"] = x.ms;
      j["hz"] = x.hz;
      j["ch"] = x.canales;
      j["ok"] = x.valido;
      if (!x.valido) j["motivo"] = x.motivo;
    }
    JsonArray f = d["missing"].to<JsonArray>();
    for (auto& t : c.cards) if (t.local() && !hay.count(t.id)) f.add(t.id);
    d["free"] = s_.espacioLibre();
    return ok(d);
  }
  if (ruta == "/audio/delete") {
    std::string id = o["id"] | "";
    if (!idLocalValido(id)) return error(400, "Audio no válido");
    for (auto& t : cargar().cards)
      if (t.local() && t.id == id) return error(400, "Quita antes el audio de su ficha");
    if (!s_.borrarAudio(id, e)) return error(400, e);
    d["ok"] = true;
    return ok(d);
  }
  if (ruta == "/bt") {
    std::string accion = o["action"] | "";
    if (accion == "scan" && !s_.explorarBt(true, e)) return error(400, e);
    if (accion == "stop") s_.explorarBt(false, e);
    if (accion == "choose" && !s_.elegirBt(o["index"] | 99u, e)) return error(400, e);
    if (accion == "forget") s_.olvidarBt();
    Respuesta r;
    r.json = s_.estadoBt();
    return r;
  }
  if (ruta == "/places") return lugares(o);
  if (ruta == "/diag") {
    Respuesta r;
    r.json = s_.diagnostico();
    return r;
  }
  return error(400, "Ruta desconocida");
}

Respuesta Web::lugares(JsonDocument& o) {
  if (!lugares_) return error(400, "Ruta desconocida");
  std::string accion = o["action"] | "", id = o["id"] | "", e;
  JsonDocument d;
  bool cambia_actual = false;
  if (accion == "add") {
    std::string nuevo;
    if (!lugares_->crear(o["nombre"] | "", nuevo, e)) return error(400, e);
  } else if (accion == "rename") {
    if (!lugares_->renombrar(id, o["nombre"] | "", e)) return error(400, e);
  } else if (accion == "delete") {
    if (!lugares_->borrar(id, e)) return error(400, e);
  } else if (accion == "wifi") {
    if (!lugares_->ponerRed(id, o["ssid"] | "", o["clave"] | "", e)) return error(400, e);
  } else if (accion == "wifi_del") {
    if (!lugares_->quitarRed(id, o["ssid"] | "", e)) return error(400, e);
  } else if (accion == "echo") {
    if (!lugares_->ponerEcho(lugares_->idActual(), o["echo"] | "", e)) return error(400, e);
    cambia_actual = true;
  } else if (accion == "spotify") {
    std::string cliente = o["cliente"] | "", url;
    if (!lugares_->existe(id)) return error(400, "Ese lugar no existe");
    if (cliente.size() != 32 || cliente.find_first_not_of("0123456789abcdef") != std::string::npos)
      return error(400, "El ID de cliente de Spotify tiene 32 caracteres (0-9 y a-f)");
    if (!s_.accesoSpotify(cliente, Lugares::archivoAuth(id), url, e)) return error(400, e);
    d["url"] = url;
    return ok(d);
  } else if (accion == "spotify_end") {
    if (!s_.terminarSpotify(o["url"] | "", e)) return error(400, e);
    cambia_actual = true;
  } else if (accion == "spotify_forget") {
    if (!lugares_->olvidarSpotify(id, e)) return error(400, e);
    cambia_actual = id == lugares_->idActual();
  } else if (!accion.empty()) {
    return error(400, "Acción desconocida");
  }
  if (cambia_actual) s_.lugarCambiado();
  Respuesta r;
  r.json = lugares_->resumen();
  return r;
}

}  // namespace td
