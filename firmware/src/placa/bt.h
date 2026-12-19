// Adaptador de ESP32-A2DP (con a2dp.patch) a RadioBt. La pila arranca
// inactiva: sin exploración ni reconexión automáticas. Los eventos de la pila
// llegan por una cola y el bucle principal los entrega al Enlace.
#pragma once
#include "nucleo/enlace.h"
#include "nucleo/local.h"

namespace td {

class RadioA2dp : public RadioBt {
 public:
  void iniciar(SesionLocal* sesion, const std::string& nombre);  // nombre con el que se anuncia por Bluetooth
  bool conectar(const Direccion& d) override;
  void desconectar() override;
  void explorar(bool activo) override;
  void olvidarVinculo(const Direccion& d) override;
  void entregar(Enlace& enlace);  // vacía la cola de eventos
  int estadoPila();
  int vinculados();
};

}  // namespace td
