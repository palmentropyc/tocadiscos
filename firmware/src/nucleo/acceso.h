// Vinculación de navegadores. Mismo formato que vinculos.json del firmware
// MicroPython: lista de huellas SHA-256 de la clave de 48 hex del navegador.
#pragma once
#include "interfaces.h"

namespace td {

class Acceso {
 public:
  Acceso(Almacen& almacen, Reloj& reloj);
  static std::string huella(const std::string& clave);  // "" si la clave no es válida
  bool vinculada(const std::string& h) const;
  bool pendiente();
  bool solicitar(const std::string& h, std::string& error);
  void confirmar();
  void olvidar();
  size_t cuantas() const { return claves_.size(); }

 private:
  Almacen& almacen_;
  Reloj& reloj_;
  std::vector<std::string> claves_;
  std::string pend_;
  uint32_t inicio_ = 0;
  void guardar();
};

}  // namespace td
