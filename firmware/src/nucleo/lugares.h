// Lugares: cada casa tiene sus redes wifi, su Echo de Spotify, su altavoz
// Bluetooth y su cuenta de Spotify. Al arrancar, la red conocida que se vea
// decide el lugar. Sin red conocida se queda el último.
//
// Archivos:
//   lugares.json       [no secreto] {"actual":"casa","lugares":[{"id","nombre","echo","redes":[ssid]}]}
//   wifi.json          [secreto] [[ssid, clave], ...]; el formato antiguo [ssid, clave] se convierte
//   auth-<id>.json     [secreto] [client_id, refresh_token] de la cuenta de Spotify del lugar
//   bt-<id>.json       {"addr","name"} del altavoz Bluetooth del lugar
// Un auth.json o bt.json sueltos (de tocadiscos.py o de una migración) pasan
// al lugar actual al cargar.
#pragma once
#include "interfaces.h"
#include <mutex>

namespace td {

struct Lugar {
  std::string id, nombre, echo;
  std::vector<std::string> redes;
};

struct Red {
  std::string ssid, clave;
};

class Lugares {
 public:
  static constexpr size_t MAX_LUGARES = 4, MAX_REDES = 4;
  explicit Lugares(Almacen& a) : a_(a) {}
  // Lee y migra. echo_coleccion da nombre al Echo del primer lugar.
  void cargar(const std::string& echo_coleccion);
  std::vector<Lugar> todos() const;
  bool actual(Lugar& l) const;  // false si no hay ninguno
  std::string idActual() const;
  std::vector<Red> redes() const;
  // visibles: SSID de más a menos intensidad. Elige la primera red conocida,
  // fija su lugar y lo guarda. false si no se ve ninguna conocida.
  bool elegir(const std::vector<std::string>& visibles, Red& red, bool& cambio);
  bool crear(const std::string& nombre, std::string& id, std::string& error);
  bool renombrar(const std::string& id, const std::string& nombre, std::string& error);
  bool borrar(const std::string& id, std::string& error);  // no el actual
  bool ponerRed(const std::string& id, const std::string& ssid, const std::string& clave, std::string& error);
  bool quitarRed(const std::string& id, const std::string& ssid, std::string& error);
  bool ponerEcho(const std::string& id, const std::string& echo, std::string& error);
  bool olvidarSpotify(const std::string& id, std::string& error);
  bool existe(const std::string& id) const;
  // ¿Usa otro lugar este altavoz? Entonces no se borran sus claves de vínculo.
  bool btEnOtroLugar(const std::string& hex) const;
  std::string resumen() const;  // JSON sin claves para la web
  static std::string archivoAuth(const std::string& id) { return "auth-" + id + ".json"; }
  static std::string archivoBt(const std::string& id) { return "bt-" + id + ".json"; }

 private:
  Almacen& a_;
  mutable std::mutex m_;
  std::vector<Lugar> l_;
  std::vector<Red> redes_;
  std::string actual_;
  bool guardar();
  bool guardarRedes();
  Lugar* buscar(const std::string& id);
  const Lugar* buscar(const std::string& id) const;
  void pasarAlActual(const std::string& suelto, const std::string& destino);
};

bool nombreLugarValido(const std::string& n);

}  // namespace td
