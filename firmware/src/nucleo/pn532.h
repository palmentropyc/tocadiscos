// PN532 por SPI, solo lectura ISO14443A. Portado de lector.py. La placa
// configura el bus en modo 0, LSB primero, 500 kHz, CS en D27.
#pragma once
#include "interfaces.h"

namespace td {

struct BusSpi {
  virtual ~BusSpi() = default;
  virtual void seleccionar(bool activo) = 0;  // CS bajo = activo
  virtual void escribir(const uint8_t* d, size_t n) = 0;
  virtual void leer(uint8_t* d, size_t n) = 0;
  virtual void esperarUs(uint32_t us) = 0;
  virtual void dormirMs(uint32_t ms) = 0;
};

enum class Lectura { Nada, Tarjeta, Error };

class Pn532 {
 public:
  explicit Pn532(BusSpi& bus) : bus_(bus) {}
  bool iniciar();  // false si no responde un PN532
  // Versión del firmware del PN532 leída en el último iniciar() correcto (p. ej. 1.6).
  uint8_t version() const { return ver_; }
  uint8_t revision() const { return rev_; }
  // Una pasada. En Tarjeta deja el UID en hexadecimal mayúsculas.
  Lectura leer(std::string& uid);

 private:
  BusSpi& bus_;
  uint8_t ver_ = 0, rev_ = 0;
  void io(const uint8_t* salida, size_t n, uint8_t* entrada = nullptr, size_t m = 0);
  bool recibir(uint8_t* d, size_t n);
  bool orden(uint8_t codigo, const uint8_t* params, size_t n, uint8_t* resp, size_t& largo);
};

// Retirada: el PN532 alterna lecturas con y sin la tarjeta que sigue apoyada
// (la deja seleccionada y la siguiente búsqueda no la ve). Solo cuenta como
// retirada tras VACIAS lecturas vacías seguidas, unos 0,6 s.
// Recuperación tras fallos: tras 6 fallos seguidos se reinicia el lector con
// esperas crecientes (1, 2, 4… hasta 60 s) sin bloquear la web.
class Sondeo {
 public:
  static constexpr uint32_t INTERVALO = 190;
  static constexpr int VACIAS = 3;
  struct Cambio { bool hay = false; std::string uid; };  // uid vacío = retirada
  Sondeo(Pn532& lector, Reloj& reloj) : lector_(lector), reloj_(reloj) {}
  bool iniciar();
  Cambio paso();
  bool disponible() const { return ok_; }
  const std::string& uid() const { return uid_; }
  uint32_t fallos() const { return fallos_totales_; }
  uint32_t reinicios() const { return reinicios_; }

 private:
  Pn532& lector_;
  Reloj& reloj_;
  bool ok_ = false;
  std::string uid_;
  uint32_t ultimo_ = 0, reintento_ = 0, espera_ = 1000, fallos_totales_ = 0, reinicios_ = 0;
  int seguidos_ = 0, vacias_ = 0;
};

}  // namespace td
