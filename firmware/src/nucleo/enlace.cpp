#include "enlace.h"
#include <ArduinoJson.h>
#include <algorithm>

namespace td {

std::string aHex(const Direccion& d) {
  static const char x[] = "0123456789ABCDEF";
  std::string s;
  for (uint8_t b : d) { s += x[b >> 4]; s += x[b & 15]; }
  return s;
}

bool deHex(const std::string& s, Direccion& d) {
  if (s.size() != 12) return false;
  for (int i = 0; i < 6; i++) {
    int v = 0;
    for (int j = 0; j < 2; j++) {
      char c = s[2 * i + j];
      int n = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (n < 0) return false;
      v = v * 16 + n;
    }
    d[i] = (uint8_t)v;
  }
  return true;
}

std::string Encontrado::corto() const { return aHex(dir).substr(8); }

Enlace::Enlace(RadioBt& radio, Almacen& almacen, Reloj& reloj) : radio_(radio), almacen_(almacen), reloj_(reloj) { cargar(); }

void Enlace::cargar() {
  std::string s;
  JsonDocument doc;
  hay_destino_ = false;
  nombre_.clear();
  if (almacen_.leer(archivo_, s) && !deserializeJson(doc, s) && deHex(doc["addr"] | "", destino_)) {
    hay_destino_ = true;
    nombre_ = doc["name"] | "Altavoz";
  }
}

void Enlace::archivo(const std::string& nombre) {
  Direccion antes = destino_;
  bool habia = hay_destino_;
  archivo_ = nombre;
  cargar();
  if (habia && (!hay_destino_ || antes != destino_)) {
    liberar();
    motivo_.clear();
  }
}

bool Enlace::solicitar() {
  if (!hay_destino_) { fallar("Sin altavoz Bluetooth. Empareja uno en Ajustes."); return false; }
  if (estado_ == EstadoEnlace::Explorando) pararExploracion();
  querido_ = true;
  if (estado_ == EstadoEnlace::Conectado || estado_ == EstadoEnlace::Conectando) return true;
  intentos_ = 0;
  fallos_auth_ = 0;
  motivo_.clear();
  intentar();
  return true;
}

void Enlace::intentar() {
  intentos_++;
  estado_ = EstadoEnlace::Conectando;
  plazo_ = reloj_.ms() + ESPERA_CONEXION;
  if (!radio_.conectar(destino_)) {
    estado_ = EstadoEnlace::Esperando;
    plazo_ = reloj_.ms() + PAUSA_REINTENTO;
  }
}

void Enlace::fallar(const char* motivo) {
  motivo_ = motivo;
  estado_ = EstadoEnlace::Error;
  querido_ = false;
  audio_ = false;
}

void Enlace::liberar() {
  bool habia = estado_ == EstadoEnlace::Conectado || estado_ == EstadoEnlace::Conectando;
  querido_ = false;
  audio_ = false;
  if (habia) radio_.desconectar();
  if (estado_ != EstadoEnlace::Explorando) estado_ = EstadoEnlace::Libre;
}

void Enlace::paso() {
  uint32_t ahora = reloj_.ms();
  switch (estado_) {
    case EstadoEnlace::Conectando:
      if (diferencia(ahora, plazo_) >= 0) {
        radio_.desconectar();
        if (intentos_ >= INTENTOS) fallar("El altavoz Bluetooth no responde. ¿Está encendido y cerca?");
        else { estado_ = EstadoEnlace::Esperando; plazo_ = ahora + PAUSA_REINTENTO; }
      }
      break;
    case EstadoEnlace::Esperando:
      if (diferencia(ahora, plazo_) >= 0) intentar();
      break;
    case EstadoEnlace::Explorando:
      if (diferencia(ahora, inicio_exploracion_) >= (int32_t)EXPLORACION) pararExploracion();
      break;
    default:
      break;
  }
}

void Enlace::alConectar() {
  if (!querido_) { radio_.desconectar(); return; }
  estado_ = EstadoEnlace::Conectado;
  fallos_auth_ = 0;
  motivo_.clear();
}

void Enlace::alDesconectar() {
  bool estaba = estado_ == EstadoEnlace::Conectado;
  audio_ = false;
  if (!querido_) { if (estado_ != EstadoEnlace::Explorando) estado_ = EstadoEnlace::Libre; return; }
  if (estaba) {  // pérdida del enlace en uso: un reintento completo
    perdidas_++;
    intentos_ = INTENTOS - 1;
    estado_ = EstadoEnlace::Esperando;
    plazo_ = reloj_.ms() + PAUSA_REINTENTO;
  } else if (estado_ == EstadoEnlace::Conectando) {
    if (intentos_ >= INTENTOS) fallar("El altavoz Bluetooth no responde. ¿Está encendido y cerca?");
    else { estado_ = EstadoEnlace::Esperando; plazo_ = reloj_.ms() + PAUSA_REINTENTO; }
  }
}

void Enlace::alAudio(bool iniciado) { audio_ = iniciado && estado_ == EstadoEnlace::Conectado; }

void Enlace::alFalloAutenticacion() {
  if (++fallos_auth_ >= 2) {
    radio_.desconectar();
    fallar("El altavoz rechazó el vínculo. Vuelve a emparejarlo en Ajustes.");
  }
}

bool Enlace::explorar() {
  if (querido_) return false;  // no explorar con audio en curso
  encontrados_.clear();
  estado_ = EstadoEnlace::Explorando;
  inicio_exploracion_ = reloj_.ms();
  radio_.explorar(true);
  return true;
}

void Enlace::pararExploracion() {
  if (estado_ != EstadoEnlace::Explorando) return;
  radio_.explorar(false);
  estado_ = EstadoEnlace::Libre;
}

void Enlace::alEncontrar(const std::string& nombre, const Direccion& d, int rssi) {
  if (estado_ != EstadoEnlace::Explorando || nombre.empty()) return;
  for (auto& e : encontrados_)
    if (e.dir == d) { e.rssi = std::max(e.rssi, rssi); return; }
  if (encontrados_.size() < 12) encontrados_.push_back({nombre.substr(0, 40), d, rssi});
}

bool Enlace::elegir(size_t indice, std::string& error) {
  if (indice >= encontrados_.size()) { error = "Vuelve a buscar altavoces"; return false; }
  pararExploracion();
  if (hay_destino_ && destino_ != encontrados_[indice].dir) olvidarVinculo(destino_);
  destino_ = encontrados_[indice].dir;
  nombre_ = encontrados_[indice].nombre;
  hay_destino_ = true;
  JsonDocument doc;
  doc["addr"] = aHex(destino_);
  doc["name"] = nombre_;
  std::string s;
  serializeJson(doc, s);
  if (!almacen_.escribir(archivo_, s)) { error = "No se pudo guardar"; return false; }
  return solicitar();
}

void Enlace::olvidar() {
  liberar();
  if (hay_destino_) olvidarVinculo(destino_);
  hay_destino_ = false;
  nombre_.clear();
  almacen_.borrar(archivo_);
}

}  // namespace td
