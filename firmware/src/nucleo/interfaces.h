// Contratos entre el núcleo portable y la placa. El núcleo no conoce Arduino:
// en el ordenador se sustituyen por dobles deterministas (test/dobles.h).
#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace td {

struct Reloj {
  virtual ~Reloj() = default;
  virtual uint32_t ms() = 0;
  virtual void dormir(uint32_t ms) = 0;
};

inline int32_t diferencia(uint32_t ahora, uint32_t antes) { return (int32_t)(ahora - antes); }

// Archivos pequeños de configuración. escribir() es atómica: o queda la
// versión nueva completa o la anterior.
struct Almacen {
  virtual ~Almacen() = default;
  virtual bool leer(const std::string& nombre, std::string& datos) = 0;
  virtual bool escribir(const std::string& nombre, const std::string& datos) = 0;
  virtual bool borrar(const std::string& nombre) = 0;
};

// Lectura secuencial por bloques de un audio (flash o microSD).
struct Bloques {
  virtual ~Bloques() = default;
  virtual size_t leer(uint8_t* destino, size_t n) = 0;  // 0 = fin
  virtual size_t tamano() = 0;
  virtual bool error() { return false; }  // fallo de lectura, distinto del fin
};

struct Medios {
  virtual ~Medios() = default;
  virtual Bloques* abrir(const std::string& id) = 0;  // nullptr si no existe
  virtual void cerrar(Bloques* b) = 0;
};

enum class Evento { Aceptada, Bloqueada, Desconocida, Error };

struct Avisador {
  virtual ~Avisador() = default;
  virtual void aviso(Evento e) = 0;
};

}  // namespace td
