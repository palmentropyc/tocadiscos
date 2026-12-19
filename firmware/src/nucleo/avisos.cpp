#include "avisos.h"

namespace td {

// Melodías cortas: aceptada sube, bloqueada baja, desconocida pregunta con
// tres notas agudas y error es grave. Entre nota y nota, 25 ms de silencio.
const std::vector<Nota>& Zumbador::melodia(Evento e) {
  static const std::vector<Nota> m[4] = {
      {{1047, 70}, {1568, 110}},              // Aceptada: do, sol
      {{784, 110}, {523, 180}},               // Bloqueada: sol, do grave
      {{1568, 50}, {1568, 50}, {1568, 50}},   // Desconocida
      {{440, 150}, {330, 300}},               // Error: la, mi graves
  };
  return m[(int)e];
}

void Zumbador::aviso(Evento e) {
  uint32_t ahora = reloj_.ms();
  if (silencio_) return;
  if (hay_ultimo_ && diferencia(ahora, ultimo_) < 1200) return;
  hay_ultimo_ = true;
  ultimo_ = ahora;
  melodia_ = &melodia(e);
  nota_ = 0;
  encendido_ = false;
  siguiente_ = ahora;
  paso();
}

void Zumbador::paso() {
  if (!melodia_) return;
  uint32_t ahora = reloj_.ms();
  if (diferencia(ahora, siguiente_) < 0) return;
  if (!encendido_) {
    const Nota& n = (*melodia_)[nota_];
    pin_.tono(n.hz);
    encendido_ = true;
    siguiente_ = ahora + n.ms;
  } else {
    pin_.tono(0);
    encendido_ = false;
    siguiente_ = ahora + 25;
    if (++nota_ >= melodia_->size()) melodia_ = nullptr;
  }
}

void Cambio::confirmada(const std::string& clave, uint32_t) { pista_ = clave; }

}  // namespace td
