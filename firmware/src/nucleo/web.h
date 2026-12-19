// Reglas de la web local, portadas de localweb.py y main.py:route. Sin
// sockets: la placa entrega cabeceras y cuerpo y envía la respuesta.
#pragma once
#include "acceso.h"
#include "coleccion.h"
#include "lugares.h"
#include "spotify.h"
#include <map>
#include <ArduinoJson.h>

namespace td {

struct Peticion {
  std::string metodo, ruta, cuerpo;
  std::map<std::string, std::string> cabeceras;  // nombres en minúsculas
  std::string cabecera(const std::string& n) const {
    auto i = cabeceras.find(n);
    return i == cabeceras.end() ? "" : i->second;
  }
};

struct Respuesta {
  int codigo = 200;
  std::string json;    // vacío y pagina=true → index.html
  bool pagina = false;
};

struct AudioInfo {
  std::string id;
  uint32_t bytes = 0, ms = 0;
  int hz = 0, canales = 0;
  bool valido = false;
  std::string motivo;
};

struct Servicios {
  virtual ~Servicios() = default;
  virtual std::string ip() = 0;
  virtual bool lector() = 0;
  virtual std::string ultimoUid() = 0;
  virtual void aprender(bool activo) = 0;
  virtual bool aprendiendo() = 0;
  virtual bool dispositivos(std::vector<std::string>& n, std::string& e) = 0;
  virtual bool actual(Actual& a, std::string& e) = 0;
  virtual Resultado alternar(const Tarjeta& t) = 0;  // espera el resultado
  virtual std::vector<AudioInfo> audios() = 0;
  virtual uint32_t espacioLibre() = 0;
  virtual bool borrarAudio(const std::string& id, std::string& e) = 0;
  virtual std::string estadoBt() = 0;  // objeto JSON
  virtual bool explorarBt(bool activo, std::string& e) = 0;
  virtual bool elegirBt(size_t indice, std::string& e) = 0;
  virtual void olvidarBt() = 0;
  virtual std::string diagnostico() = 0;  // objeto JSON
  virtual void coleccionGuardada(const Coleccion& c) = 0;
  // Lugares: devuelve la dirección de inicio de sesión de Spotify para la
  // cuenta que se guardará en archivo; terminar hace el intercambio por TLS.
  virtual bool accesoSpotify(const std::string& cliente, const std::string& archivo, std::string& url, std::string& e) = 0;
  virtual bool terminarSpotify(const std::string& pegado, std::string& e) = 0;
  virtual void lugarCambiado() = 0;  // vuelve a aplicar Echo, altavoz y cuenta del lugar actual
};

class Web {
 public:
  static constexpr size_t MAX_SUBIDA = 6 * 1024 * 1024;
  Web(Acceso& acceso, Almacen& almacen, Servicios& s) : acceso_(acceso), almacen_(almacen), s_(s) {}
  Respuesta atender(const Peticion& p);
  // Comprueba una subida antes de recibir el cuerpo (POST /upload?id=…).
  bool permitirSubida(const Peticion& p, std::string& id, Respuesta& error);
  Coleccion cargar();
  bool boton() { if (acceso_.pendiente()) { acceso_.confirmar(); return true; } return false; }
  Acceso& acceso() { return acceso_; }
  void lugares(Lugares* l) { lugares_ = l; }

 private:
  Acceso& acceso_;
  Almacen& almacen_;
  Servicios& s_;
  Lugares* lugares_ = nullptr;
  bool comun(const Peticion& p, std::string& huella, Respuesta& r);
  Respuesta info();
  Respuesta lugares(JsonDocument& o);
  Respuesta ruta(const std::string& ruta, const std::string& cuerpo);
};

Respuesta error(int codigo, const std::string& mensaje);

}  // namespace td
