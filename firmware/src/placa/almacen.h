// Archivos en LittleFS: configuración en la raíz y audios en /a/<id>.mp3.
// microSD opcional por HSPI (D14, D32, D13, D26) con audios en /mp3/<id>.mp3.
#pragma once
#include <FS.h>
#include <atomic>
#include <mutex>
#include "nucleo/interfaces.h"
#include "nucleo/web.h"

namespace td {

class AlmacenLfs : public Almacen {
 public:
  bool iniciar();  // monta (formatea si está vacía) y limpia restos de cortes
  bool leer(const std::string& nombre, std::string& datos) override;
  bool escribir(const std::string& nombre, const std::string& datos) override;
  bool borrar(const std::string& nombre) override;
  uint32_t total();
  uint32_t usado();
};

class MediosFs : public Medios {
 public:
  bool iniciarSd();  // false si no hay tarjeta o lector
  // Vuelve a montar la microSD si se cambió con la placa encendida o se metió
  // después de arrancar. No hace nada mientras haya un audio de la tarjeta
  // abierto, ni más de una vez cada 10 s (salvo con forzar).
  void revisarSd(bool forzar = false);
  bool sd() const { return sd_; }
  Bloques* abrir(const std::string& id) override;
  void cerrar(Bloques* b) override;
  std::vector<AudioInfo> listar(Almacen& cache);
  bool borrar(const std::string& id, std::string& error);
  uint32_t libre();
  // Subida en curso a /a/<id>.tmp
  bool empezar(const std::string& id);
  bool escribir(const uint8_t* d, size_t n);
  bool terminar(Almacen& cache, AudioInfo& info);
  void abortar();

 private:
  bool sd_ = false;
  std::atomic<int> sd_abiertos_{0};  // audios de la microSD abiertos ahora
  uint32_t sd_revisada_ = 0;
  std::recursive_mutex m_;  // listar y abrir, desde el bucle principal y la web
  File subida_;
  std::string id_subida_;
  bool fallo_subida_ = false;
};

}  // namespace td
