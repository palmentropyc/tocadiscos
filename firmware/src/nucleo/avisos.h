// Zumbador sin bloquear el bucle y reglas de cambio de tarjeta, portadas de
// avisos.py. Los patrones y tiempos son los mismos.
#pragma once
#include "interfaces.h"
#include <vector>

namespace td {

// Salida del zumbador: una nota en Hz, 0 = silencio. Un zumbador pasivo
// toca la nota; uno activo suena con su tono propio mientras haya nota.
struct Pin {
  virtual ~Pin() = default;
  virtual void tono(uint16_t hz) = 0;
};

struct Nota {
  uint16_t hz, ms;
};

class Zumbador : public Avisador {
 public:
  Zumbador(Pin& pin, Reloj& reloj) : pin_(pin), reloj_(reloj) {}
  void aviso(Evento e) override;
  void paso();  // llamar a menudo desde el bucle
  void silenciar(bool s) { silencio_ = s; }
  bool sonando() const { return melodia_ != nullptr; }
  static const std::vector<Nota>& melodia(Evento e);

 private:
  Pin& pin_;
  Reloj& reloj_;
  bool silencio_ = false, hay_ultimo_ = false, encendido_ = false;
  uint32_t ultimo_ = 0, siguiente_ = 0;
  const std::vector<Nota>* melodia_ = nullptr;
  size_t nota_ = 0;
};

// Última pista que una tarjeta llegó a hacer sonar. Cambiar de tarjeta no
// tiene espera: el modo «bloqueo» es el que impide cambiar.
class Cambio {
 public:
  void confirmada(const std::string& clave, uint32_t ahora);
  const std::string& pista() const { return pista_; }

 private:
  std::string pista_;
};

}  // namespace td
