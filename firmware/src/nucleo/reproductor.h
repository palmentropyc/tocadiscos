// Descodificación MP3 por bloques para A2DP. Nunca carga el archivo entero:
// lee 4 kB cada vez de flash o microSD y entrega estéreo 16 bits a 44,1 kHz,
// el formato que pide la pila SBC. Admite mono y estéreo, cualquier frecuencia
// de MPEG-1/2/2.5, etiquetas ID3v2 y archivos truncados (acaba en el último
// fotograma completo).
#pragma once
#include "interfaces.h"
#include <atomic>
#include <memory>

#include "minimp3.h"

namespace td {

struct Muestra {  // misma disposición que Frame de ESP32-A2DP; el anillo la guarda en 32 bits
  int16_t l, r;
};
static_assert(sizeof(Muestra) == 4, "el anillo guarda cada muestra en una palabra");

// Cola de un productor y un consumidor sin bloqueo. La memoria se reserva solo
// mientras hay un audio abierto: en reposo, el TLS de Spotify necesita esos 20 kB.
class Anillo {
 public:
  explicit Anillo(size_t capacidad);
  ~Anillo() { liberar(); }
  Anillo(const Anillo&) = delete;
  Anillo& operator=(const Anillo&) = delete;
  bool reservar();
  void liberar();
  bool reservado() const { return listo_; }
  size_t libres() const;
  size_t ocupadas() const;
  size_t meter(const Muestra* m, size_t n);
  size_t sacar(Muestra* m, size_t n);
  void vaciar();

 private:
  // Cada muestra estéreo es una palabra de 32 bits: en la placa el anillo va
  // a la IRAM libre (~28 kB que solo admiten accesos de 32 bits), y deja la
  // DRAM para el decodificador. En cuatro trozos por la fragmentación.
  static constexpr size_t TROZOS = 4;
  uint32_t* trozos_[TROZOS] = {};
  size_t cap_, trozo_;
  bool listo_ = false;
  uint32_t& en(size_t i) { return trozos_[i / trozo_][i % trozo_]; }
  std::atomic<size_t> escritura_{0}, lectura_{0};
};

struct Analisis {
  bool valido = false;
  std::string motivo;
  uint32_t ms = 0, fotogramas = 0, bytes = 0;
  int hz = 0, canales = 0, kbps = 0;
  bool truncado = false;
  bool reintentar = false;  // no se pudo analizar ahora (memoria): el resultado no es del archivo
};

// Recorre los fotogramas sin descodificar para validar y medir duración.
Analisis analizar(Bloques& b);

class Decodificador {
 public:
  static constexpr int SALIDA_HZ = 44100;
  Decodificador();  // reserva ~30 kB: crearlo solo mientras suena
  bool reservado() const;  // false si faltó memoria (el ESP32 no lanza excepciones)
  ~Decodificador();
  void abrir(Bloques* b, int ganancia_pct);
  // Vuelca al anillo lo pendiente y descodifica fotogramas mientras quepa.
  // false = fin o error. true sin avanzar = anillo lleno.
  bool paso(Anillo& a);
  bool fin() const { return fin_ && !pendiente_; }
  const std::string& error() const { return error_; }
  uint64_t muestrasEntrada() const { return muestras_; }
  uint32_t msDescodificados() const { return hz_ ? (uint32_t)(muestras_ * 1000 / hz_) : 0; }
  int hz() const { return hz_; }
  int canales() const { return canales_; }
  bool truncado() const { return truncado_; }

 private:
  std::unique_ptr<mp3dec_t> dec_;
  std::unique_ptr<uint8_t[]> scratch_, entrada_;
  std::unique_ptr<int16_t[]> pcm_;
  Bloques* b_ = nullptr;
  size_t lleno_ = 0, pos_ = 0;
  bool agotado_ = false, fin_ = true, truncado_ = false;
  std::string error_;
  int ganancia_ = 70, hz_ = 0, canales_ = 0;
  uint64_t muestras_ = 0;
  uint32_t fase_ = 0;  // 16.16 dentro del fotograma pendiente
  int pendiente_ = 0;  // muestras de entrada del fotograma en pcm_
  bool rellenar();
  bool volcar(Anillo& a);  // true si vació el fotograma pendiente
  bool descodificar();     // un fotograma a pcm_
};

}  // namespace td
