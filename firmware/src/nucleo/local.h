// Reproducción local: archivo → descodificador → anillo → A2DP.
// Tres contextos en la placa: bucle principal (órdenes y paso), tarea
// productora (producir) y tarea de Bluetooth (leer). Las órdenes y la
// producción se serializan con un mutex; leer solo toca el anillo y atómicos.
#pragma once
#include "enlace.h"
#include "reproductor.h"
#include <mutex>

namespace td {

enum class EstadoLocal { Inactivo, Conectando, Sonando, Pausado, Terminado, Error };
const char* nombre(EstadoLocal e);

struct FuenteLocal {
  virtual ~FuenteLocal() = default;
  virtual bool iniciar(const std::string& id, int ganancia) = 0;
  virtual void pausar() = 0;
  virtual void reanudar() = 0;
  virtual void parar() = 0;
  virtual EstadoLocal estado() const = 0;
  virtual const std::string& id() const = 0;
  virtual const std::string& motivo() const = 0;
};

class SesionLocal : public FuenteLocal {
 public:
  static constexpr size_t CAPACIDAD = 5120;  // ~116 ms a 44,1 kHz, 20 kB
  SesionLocal(Medios& medios, Enlace& enlace, Reloj& reloj);
  ~SesionLocal();

  // Órdenes (bucle principal)
  bool iniciar(const std::string& id, int ganancia) override;
  void pausar() override;
  void reanudar() override;
  void parar() override;
  void paso();  // supervisa enlace, fin natural y errores

  EstadoLocal estado() const override { return estado_; }
  const std::string& id() const override { return id_; }
  const std::string& motivo() const override { return motivo_; }
  uint32_t faltas() const { return faltas_.load(); }
  uint32_t msEnviados() const { return (uint32_t)(enviadas_.load() / 44.1); }
  bool memoriaReservada() const { return anillo_.reservado() || dec_ != nullptr; }

  // Tarea productora: descodifica mientras haya sitio. true si hizo trabajo.
  bool producir();
  // Tarea Bluetooth: rellena n muestras estéreo; silencio si no hay audio.
  void leer(Muestra* m, size_t n);

 private:
  Medios& medios_;
  Enlace& enlace_;
  Reloj& reloj_;
  std::mutex mutex_;
  Anillo anillo_;
  std::unique_ptr<Decodificador> dec_;  // solo mientras hay audio
  Bloques* archivo_ = nullptr;
  std::string id_, motivo_;
  EstadoLocal estado_ = EstadoLocal::Inactivo;
  std::atomic<bool> emitir_{false}, agotado_{false};
  std::atomic<int> lectores_{0};  // lecturas del callback de Bluetooth en curso
  std::atomic<uint32_t> faltas_{0};
  std::atomic<uint64_t> enviadas_{0};
  uint32_t vacio_desde_ = 0;
  bool vacio_ = false;
  void cerrar();
};

}  // namespace td
