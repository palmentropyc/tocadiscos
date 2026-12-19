#include "spotify.h"
#include <ArduinoJson.h>
#include "sha256.h"
#include <cstdio>

namespace td {

const char* nombre(Res r) {
  static const char* n[] = {"sonando", "pausado", "nada", "bloqueada", "sin_confirmar", "error", "cancelada"};
  return n[(int)r];
}

std::string codificar(const std::string& v) {
  std::string s;
  char b[4];
  for (unsigned char c : v) {
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) s += (char)c;
    else { snprintf(b, sizeof b, "%%%02X", c); s += b; }
  }
  return s;
}

static bool esPista(const std::string& uri) { return uri.rfind("spotify:track:", 0) == 0; }

// Spotify puede dar listas antiguas como spotify:user:…:playlist:ID.
static bool mismoUri(const std::string& a, const std::string& b) {
  if (a == b) return true;
  if (a.size() < 9 || b.size() < a.size()) return false;
  std::string fin = ":" + a.substr(8);
  return b.compare(b.size() - fin.size(), fin.size(), fin) == 0;
}

// Cuerpo del play: una canción va en uris; una lista o álbum, como contexto,
// con la canción por la que iba si se sabe.
static std::string cuerpoPlay(const std::string& uri, const std::string& pista, long pos) {
  JsonDocument b;
  if (esPista(uri)) b["uris"][0] = uri;
  else {
    b["context_uri"] = uri;
    if (pista.empty()) pos = 0;
    else b["offset"]["uri"] = pista;
  }
  b["position_ms"] = pos;
  std::string s;
  serializeJson(b, s);
  return s;
}

bool Spotify::renovar(std::string& error) {
  std::string s;
  JsonDocument auth;
  if (!almacen_.leer(archivo_, s) || deserializeJson(auth, s) || !auth[0].is<const char*>() || !auth[1].is<const char*>()) {
    error = "Conecta la cuenta de Spotify de este lugar en Ajustes";
    return false;
  }
  std::string cliente = auth[0].as<const char*>(), clave = auth[1].as<const char*>();
  std::string cuerpo = "grant_type=refresh_token&client_id=" + codificar(cliente) + "&refresh_token=" + codificar(clave);
  RespuestaHttp r = http_.pedir("accounts.spotify.com", "POST", "/api/token", "", cuerpo, "application/x-www-form-urlencoded");
  if (r.codigo != 200) {
    error = r.codigo ? "Spotify rechazó la renovación (" + std::to_string(r.codigo) + ")" : "Sin conexión con Spotify";
    return false;
  }
  JsonDocument filtro, doc;
  filtro["access_token"] = true;
  filtro["refresh_token"] = true;
  filtro["expires_in"] = true;
  if (deserializeJson(doc, r.cuerpo, DeserializationOption::Filter(filtro)) || !doc["access_token"].is<const char*>()) {
    error = "Respuesta de Spotify incorrecta";
    return false;
  }
  token_ = doc["access_token"].as<const char*>();
  long vida = doc["expires_in"] | 3600L;
  hay_caducidad_ = true;
  caduca_ = reloj_.ms() + (uint32_t)(vida > 120 ? vida - 60 : vida) * 1000;  // un minuto de margen
  std::string nueva = doc["refresh_token"] | "";
  if (!nueva.empty() && nueva != clave) {
    JsonDocument a;
    a.add(cliente);
    a.add(nueva);
    std::string out;
    serializeJson(a, out);
    almacen_.escribir(archivo_, out);
  }
  return true;
}

int Spotify::api(const char* metodo, const std::string& ruta, const std::string& cuerpo, std::string& respuesta,
                 std::string& error) {
  ultimo_codigo_ = 0;
  if (!token_.empty() && hay_caducidad_ && diferencia(reloj_.ms(), caduca_) >= 0) token_.clear();  // evita el 401
  for (int intento = 0; intento < 2; intento++) {
    if (token_.empty() && !renovar(error)) return -1;
    bool put = metodo[0] == 'P';
    RespuestaHttp r = http_.pedir("api.spotify.com", metodo, "/v1/me/player" + ruta, token_, cuerpo, put ? "application/json" : "");
    ultimo_codigo_ = r.codigo;
    if (r.codigo == 401) { token_.clear(); continue; }
    if (r.codigo != 200 && r.codigo != 202 && r.codigo != 204) {
      error = r.codigo ? "Spotify respondió " + std::to_string(r.codigo) : "Sin conexión con Spotify";
      return -1;
    }
    respuesta = r.codigo == 200 ? r.cuerpo : "";
    return r.codigo;
  }
  error = "Repite la autorización de Spotify";
  return -1;
}

bool Spotify::buscarDestino(const std::string& nombre, std::string& id, std::string& error) {
  std::string s;
  if (api("GET", "/devices", "", s, error) < 0) return false;
  JsonDocument filtro, doc;
  filtro["devices"][0]["id"] = true;
  filtro["devices"][0]["name"] = true;
  filtro["devices"][0]["is_restricted"] = true;
  if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) { error = "Respuesta de Spotify incorrecta"; return false; }
  int n = 0;
  for (JsonVariantConst d : doc["devices"].as<JsonArrayConst>()) {
    if (nombre != (d["name"] | "")) continue;
    n++;
    id = d["id"] | "";
    if (id.empty() || (d["is_restricted"] | true)) n = 99;
  }
  if (n != 1) { error = "Destino ausente, ambiguo o restringido"; return false; }
  return true;
}

bool Spotify::destino(const std::string& nombre, int esperas, std::string& id, std::string& error) {
  if (nombre == dest_nombre_ && !dest_id_.empty()) { id = dest_id_; return true; }
  for (int i = 0;; i++) {
    if (buscarDestino(nombre, id, error)) break;
    if (i >= esperas) return false;
    reloj_.dormir(1500);
  }
  dest_nombre_ = nombre;
  dest_id_ = id;
  return true;
}

// PUT play o pause. Si el identificador guardado ya no vale (404), se busca
// otra vez el Echo y se repite una vez.
bool Spotify::ordenar(bool pausa, const std::string& nombre, int esperas, std::string& dest, const std::string& cuerpo,
                      std::string& error) {
  for (int i = 0; i < 2; i++) {
    std::string s;
    if (api("PUT", std::string(pausa ? "/pause" : "/play") + "?device_id=" + codificar(dest), cuerpo, s, error) >= 0) return true;
    if (i || ultimo_codigo_ != 404) return false;
    dest_id_.clear();
    if (!destino(nombre, esperas, dest, error)) return false;
  }
  return false;
}

void Spotify::mantener(const std::string& nombre) {
  uint32_t ahora = reloj_.ms();
  if (hay_fallo_ && diferencia(ahora, fallo_) < 600000) return;  // tras un fallo, 10 min de calma
  std::string e, id;
  bool caduca = token_.empty() || (hay_caducidad_ && diferencia(ahora, caduca_) >= -300000);
  bool ok = true;
  if (caduca) { token_.clear(); ok = renovar(e); }
  if (ok && !nombre.empty() && !(nombre == dest_nombre_ && !dest_id_.empty())) ok = destino(nombre, 0, id, e);
  hay_fallo_ = !ok;
  if (!ok) fallo_ = ahora;
}

bool Spotify::estado(const std::string& dest, const std::string& uri, bool& mismo, bool& sonando, bool& en_destino,
                     long& posicion, std::string& error, long* duracion, std::string* pista, std::string* autor) {
  std::string s;
  if (api("GET", "", "", s, error) < 0) return false;
  JsonDocument filtro, doc;
  filtro["device"]["id"] = true;
  filtro["item"]["uri"] = true;
  filtro["is_playing"] = true;
  filtro["progress_ms"] = true;
  filtro["item"]["duration_ms"] = true;
  filtro["context"]["uri"] = true;
  filtro["item"]["artists"][0]["uri"] = true;
  if (!s.empty() && deserializeJson(doc, s, DeserializationOption::Filter(filtro))) { error = "Respuesta de Spotify incorrecta"; return false; }
  en_destino = dest == (doc["device"]["id"] | "");
  std::string item = doc["item"]["uri"] | "";
  mismo = en_destino && (esPista(uri) ? uri == item : mismoUri(uri, doc["context"]["uri"] | ""));
  if (pista) *pista = item;
  if (autor) *autor = doc["item"]["artists"][0]["uri"] | "";
  sonando = doc["is_playing"] | false;
  posicion = doc["progress_ms"] | 0L;
  if (duracion) *duracion = doc["item"]["duration_ms"] | -1L;
  return true;
}

Resultado Spotify::confirmar(const std::string& uri, const std::string& dest, bool pausa, bool ajena) {
  Resultado res;
  for (int i = 0; i < 3; i++) {
    reloj_.dormir(900);
    bool ok, activo, d;
    long p, dur = -1;
    std::string e, pista, autor;
    if (estado(dest, uri, ok, activo, d, p, e, &dur, &pista, &autor) && (ok || ajena) && activo != pausa) {
      if (!autor.empty()) artista_ = autor;
      res.r = activo ? Res::Sonando : Res::Pausado;
      if (activo && dur > 0) res.restante_ms = dur > p ? dur - p : 0;
      if (ok) { hay_propia_ = true; propia_uri_ = uri; propia_pista_ = pista; propia_pos_ = p; }
      propia_sonando_ = activo && ok;
      return res;
    }
  }
  res.r = Res::SinConfirmar;
  res.motivo = "Spotify no confirmó la orden";
  return res;
}

Resultado Spotify::accion(const std::string& uri, Modo modo, const std::string& nombre, int esperas_destino,
                          std::function<bool()> vigente) {
  Resultado res;
  std::string dest;
  if (nombre.empty()) {
    res.r = modo == Modo::Liberar ? Res::Nada : Res::Error;
    res.motivo = "Elige en Ajustes el altavoz de Spotify de este lugar";
    return res;
  }
  if (!destino(nombre, esperas_destino, dest, res.motivo)) {
    res.r = modo == Modo::Liberar ? Res::Nada : Res::Error;
    return res;
  }
  if (modo == Modo::Seguir || modo == Modo::Azar)
    return seguir(uri, modo == Modo::Seguir, nombre, esperas_destino, dest, vigente);
  // Camino rápido: para empezar una pista no hace falta saber qué suena (la
  // tarjeta sustituye lo que haya). Solo se pregunta si la pista propia puede
  // estar sonando, para no reiniciarla.
  bool propia = hay_propia_ && propia_uri_ == uri;
  if (modo == Modo::Iniciar || (modo == Modo::Reanudar && !(propia && propia_sonando_))) {
    bool retomar = modo == Modo::Reanudar && propia;
    std::string cuerpo = cuerpoPlay(uri, retomar ? propia_pista_ : "", retomar ? propia_pos_ : 0);
    if (vigente && !vigente()) { res.r = Res::Cancelada; return res; }
    if (!ordenar(false, nombre, esperas_destino, dest, cuerpo, res.motivo)) {
      // Una lista que ya no tiene la canción por la que iba: desde el principio.
      if (esPista(uri) || !retomar || propia_pista_.empty()) { res.r = Res::Error; return res; }
      if (!ordenar(false, nombre, 0, dest, cuerpoPlay(uri, "", 0), res.motivo)) { res.r = Res::Error; return res; }
    }
    return confirmar(uri, dest, false, false);
  }
  bool mismo, sonando, en_destino;
  long ms, dur = -1;
  std::string pista;
  if (!estado(dest, uri, mismo, sonando, en_destino, ms, res.motivo, &dur, &pista)) {
    res.r = modo == Modo::Liberar ? Res::Nada : Res::Error;
    return res;
  }
  if (mismo) { hay_propia_ = true; propia_uri_ = uri; propia_pista_ = pista; propia_pos_ = ms; propia_sonando_ = sonando; }
  else if (propia) propia_sonando_ = false;
  bool ajena = false;  // pausar lo que suena en el altavoz aunque no sea nuestro
  if (modo == Modo::Liberar) {
    if (!sonando || !en_destino) { res.r = Res::Nada; return res; }
    modo = Modo::Pausar;
    ajena = !mismo;  // la tarjeta manda: el altavoz queda libre para el audio local
  }
  if (sonando && !mismo && !ajena) {
    if (modo == Modo::Pausar) { res.r = Res::Nada; return res; }  // no es nuestra: no se toca
    sonando = false;  // la tarjeta manda: se sustituye
  }
  if (modo == Modo::Pausar && !sonando) { res.r = Res::Nada; return res; }
  if (modo == Modo::Reanudar && sonando) {
    res.r = Res::Sonando;
    if (dur > 0) res.restante_ms = dur > ms ? dur - ms : 0;
    return res;
  }
  bool pausa = sonando && modo != Modo::Iniciar;
  std::string cuerpo;
  if (!pausa) {
    bool retomar = mismo && (modo == Modo::Alternar || modo == Modo::Reanudar);
    cuerpo = cuerpoPlay(uri, retomar ? pista : "", retomar ? ms : 0);
  }
  if (vigente && !vigente()) { res.r = Res::Cancelada; return res; }
  if (!ordenar(pausa, nombre, esperas_destino, dest, cuerpo, res.motivo)) {
    res.r = Res::Error;
    return res;
  }
  return confirmar(uri, dest, pausa, ajena);
}

Resultado Spotify::seguir(const std::string& reserva, bool artista, const std::string& nombre, int esperas,
                          std::string& dest, std::function<bool()> vigente) {
  Resultado res;
  bool mismo, sonando, en_destino;
  long ms, dur = -1;
  std::string pista, autor;
  if (!estado(dest, reserva, mismo, sonando, en_destino, ms, res.motivo, &dur, &pista, &autor)) {
    res.r = Res::Error;
    return res;
  }
  if (!autor.empty()) artista_ = autor;
  if (vigente && !vigente()) { res.r = Res::Cancelada; return res; }
  if (sonando && en_destino) {  // el botón pausa lo que suene en el altavoz
    if (!ordenar(true, nombre, esperas, dest, "", res.motivo)) { res.r = Res::Error; return res; }
    if (hay_propia_) propia_sonando_ = false;
    return confirmar(reserva, dest, true, true);
  }
  if (en_destino && !pista.empty() && ms > 0 && (dur < 0 || ms < dur - 3000)) {  // pausada a medias: reanudar
    if (!ordenar(false, nombre, esperas, dest, "", res.motivo)) { res.r = Res::Error; return res; }
    res = confirmar(pista, dest, false, true);
    res.uri = pista;
    return res;
  }
  // Acabada o nada: música del mismo artista, o la reserva.
  std::string u = artista && !artista_.empty() ? artista_ : reserva;
  if (!ordenar(false, nombre, esperas, dest, cuerpoPlay(u, "", 0), res.motivo)) {
    if (u == reserva || !ordenar(false, nombre, 0, dest, cuerpoPlay(reserva, "", 0), res.motivo)) { res.r = Res::Error; return res; }
    u = reserva;
  }
  res = confirmar(u, dest, false, false);
  res.uri = u;
  return res;
}

bool Spotify::dispositivos(std::vector<std::string>& nombres, std::string& error) {
  std::string s;
  if (api("GET", "/devices", "", s, error) < 0) return false;
  JsonDocument filtro, doc;
  filtro["devices"][0]["id"] = true;
  filtro["devices"][0]["name"] = true;
  filtro["devices"][0]["is_restricted"] = true;
  if (deserializeJson(doc, s, DeserializationOption::Filter(filtro))) { error = "Respuesta de Spotify incorrecta"; return false; }
  for (JsonVariantConst d : doc["devices"].as<JsonArrayConst>())
    if (!std::string(d["id"] | "").empty() && !(d["is_restricted"] | true)) nombres.push_back(d["name"] | "");
  return true;
}

bool Spotify::actual(Actual& a, std::string& error) {
  std::string s;
  if (api("GET", "", "", s, error) < 0) return false;
  JsonDocument filtro, doc;
  filtro["is_playing"] = true;
  filtro["item"]["type"] = true;
  filtro["item"]["id"] = true;
  filtro["item"]["name"] = true;
  filtro["item"]["artists"][0]["name"] = true;
  if (!s.empty() && deserializeJson(doc, s, DeserializationOption::Filter(filtro))) { error = "Respuesta de Spotify incorrecta"; return false; }
  if (std::string(doc["item"]["type"] | "") != "track" || std::string(doc["item"]["id"] | "").empty()) {
    error = "Pon una canción en Spotify y vuelve a intentarlo.";
    return false;
  }
  a.id = doc["item"]["id"] | "";
  a.title = doc["item"]["name"] | "";
  a.artist.clear();
  for (JsonVariantConst x : doc["item"]["artists"].as<JsonArrayConst>()) {
    if (!a.artist.empty()) a.artist += ", ";
    a.artist += x["name"] | "";
  }
  a.playing = doc["is_playing"] | false;
  return true;
}

static std::string base64url(const uint8_t* d, size_t n) {
  static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string s;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    s += a[v >> 18 & 63];
    s += a[v >> 12 & 63];
    if (i + 1 < n) s += a[v >> 6 & 63];
    if (i + 2 < n) s += a[v & 63];
  }
  return s;
}

// Valor de un parámetro de la consulta de una dirección pegada.
static std::string parametro(const std::string& url, const std::string& nombre) {
  size_t q = url.find('?');
  while (q != std::string::npos) {
    size_t i = q + 1, fin = url.find_first_of("&#", i);
    std::string par = url.substr(i, fin == std::string::npos ? std::string::npos : fin - i);
    if (par.compare(0, nombre.size() + 1, nombre + "=") == 0) return par.substr(nombre.size() + 1);
    q = fin != std::string::npos && url[fin] == '&' ? fin : std::string::npos;
  }
  return "";
}

std::string Spotify::iniciarAcceso(const std::string& cliente, const std::string& aleatorio, const std::string& destino) {
  verificador_ = aleatorio.substr(0, 64);
  estado_ = sha256hex(verificador_).substr(0, 16);
  cliente_ = cliente;
  destino_ = destino;
  acceso_desde_ = reloj_.ms();
  uint8_t h[32];
  sha256((const uint8_t*)verificador_.data(), verificador_.size(), h);
  return "https://accounts.spotify.com/authorize?client_id=" + codificar(cliente) +
         "&response_type=code&redirect_uri=" + codificar(REDIRECCION) +
         "&scope=user-read-playback-state%20user-modify-playback-state&state=" + estado_ +
         "&code_challenge_method=S256&code_challenge=" + base64url(h, 32);
}

bool Spotify::terminarAcceso(const std::string& pegado, std::string& error) {
  if (verificador_.empty() || diferencia(reloj_.ms(), acceso_desde_) > 15 * 60000) {
    error = "Pulsa otra vez Conectar Spotify";
    return false;
  }
  if (parametro(pegado, "error") == "access_denied") { error = "Has cancelado el acceso en Spotify"; return false; }
  std::string codigo = parametro(pegado, "code");
  if (codigo.empty() || codigo.size() > 1024) { error = "Pega la dirección completa de la página a la que te llevó Spotify"; return false; }
  if (parametro(pegado, "state") != estado_) { error = "Esa dirección es de otro intento. Pulsa otra vez Conectar Spotify."; return false; }
  std::string cuerpo = "grant_type=authorization_code&code=" + codificar(codigo) + "&redirect_uri=" + codificar(REDIRECCION) +
                       "&client_id=" + codificar(cliente_) + "&code_verifier=" + verificador_;
  RespuestaHttp r = http_.pedir("accounts.spotify.com", "POST", "/api/token", "", cuerpo, "application/x-www-form-urlencoded");
  if (r.codigo != 200) {
    error = r.codigo ? "Spotify rechazó el acceso (" + std::to_string(r.codigo) + "). Pulsa otra vez Conectar Spotify."
                     : "Sin conexión con Spotify";
    return false;
  }
  JsonDocument filtro, doc;
  filtro["access_token"] = true;
  filtro["refresh_token"] = true;
  if (deserializeJson(doc, r.cuerpo, DeserializationOption::Filter(filtro)) || !doc["refresh_token"].is<const char*>()) {
    error = "Respuesta de Spotify incorrecta";
    return false;
  }
  JsonDocument a;
  a.add(cliente_);
  a.add(doc["refresh_token"].as<const char*>());
  std::string out;
  serializeJson(a, out);
  if (!almacen_.escribir(destino_, out)) { error = "No se pudo guardar"; return false; }
  if (destino_ == archivo_) token_ = doc["access_token"] | "";
  verificador_.clear();
  return true;
}

}  // namespace td
