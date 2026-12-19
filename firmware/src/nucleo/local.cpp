#include "local.h"
#include <cstdio>
#include <cstring>
#include <new>
#include <thread>

namespace td {

const char* nombre(EstadoLocal e) {
  static const char* n[] = {"inactivo", "conectando", "sonando", "pausado", "terminado", "error"};
  return n[(int)e];
}

SesionLocal::SesionLocal(Medios& medios, Enlace& enlace, Reloj& reloj)
    : medios_(medios), enlace_(enlace), reloj_(reloj), anillo_(CAPACIDAD) {}

SesionLocal::~SesionLocal() { cerrar(); }

void SesionLocal::cerrar() {
  emitir_ = false;
  while (lectores_.load() > 0) std::this_thread::yield();  // el callback de Bluetooth termina su lectura
  std::lock_guard<std::mutex> g(mutex_);
  dec_.reset();
  if (archivo_) medios_.cerrar(archivo_);
  archivo_ = nullptr;
  anillo_.liberar();
}

bool SesionLocal::iniciar(const std::string& id, int ganancia) {
  cerrar();
  id_ = id;
  motivo_.clear();
  faltas_ = 0;
  enviadas_ = 0;
  agotado_ = false;
  vacio_ = false;
  {
    std::lock_guard<std::mutex> g(mutex_);
    archivo_ = medios_.abrir(id);
    if (!archivo_) { estado_ = EstadoLocal::Error; motivo_ = "Audio no encontrado"; return false; }
    const char* falta = nullptr;
    if (!anillo_.reservar()) falta = "anillo";  // primero: va a la IRAM
    else {
      dec_.reset(new (std::nothrow) Decodificador());
      if (!dec_ || !dec_->reservado()) falta = "decodificador";
    }
    if (falta) {
      dec_.reset();
      anillo_.liberar();
      fprintf(stderr, "Sin memoria para el %s\n", falta);
    }
    if (!dec_) { medios_.cerrar(archivo_); archivo_ = nullptr; estado_ = EstadoLocal::Error; motivo_ = "Sin memoria para el audio"; return false; }
    dec_->abrir(archivo_, ganancia);
  }
  if (!enlace_.solicitar()) {
    estado_ = EstadoLocal::Error;
    motivo_ = enlace_.motivo();
    cerrar();
    return false;
  }
  estado_ = EstadoLocal::Conectando;
  return true;
}

void SesionLocal::pausar() {
  if (estado_ == EstadoLocal::Sonando || estado_ == EstadoLocal::Conectando) {
    emitir_ = false;
    estado_ = EstadoLocal::Pausado;
  }
}

void SesionLocal::reanudar() {
  if (estado_ != EstadoLocal::Pausado) return;
  if (!enlace_.conectado()) {
    enlace_.solicitar();
    estado_ = EstadoLocal::Conectando;
    return;
  }
  estado_ = EstadoLocal::Sonando;
  emitir_ = true;
}

void SesionLocal::parar() {
  cerrar();
  if (estado_ != EstadoLocal::Inactivo) enlace_.liberar();
  estado_ = EstadoLocal::Inactivo;
}

bool SesionLocal::producir() {
  std::lock_guard<std::mutex> g(mutex_);
  if (!archivo_ || !dec_ || dec_->fin()) return false;
  if (estado_ != EstadoLocal::Conectando && estado_ != EstadoLocal::Sonando && estado_ != EstadoLocal::Pausado) return false;
  size_t antes = anillo_.ocupadas();
  bool sigue = dec_->paso(anillo_);
  if (!sigue) agotado_ = true;
  return sigue && anillo_.ocupadas() != antes;
}

void SesionLocal::leer(Muestra* m, size_t n) {
  size_t k = 0;
  lectores_++;
  if (emitir_) {
    k = anillo_.sacar(m, n);
    enviadas_ += k;
    if (k < n && !agotado_) faltas_++;
  }
  lectores_--;
  if (k < n) memset(m + k, 0, (n - k) * sizeof(Muestra));
}

void SesionLocal::paso() {
  enlace_.paso();
  switch (estado_) {
    case EstadoLocal::Conectando:
      if (enlace_.estado() == EstadoEnlace::Error) {
        motivo_ = enlace_.motivo();
        estado_ = EstadoLocal::Error;
        cerrar();
      } else if (enlace_.conectado()) {
        estado_ = EstadoLocal::Sonando;
        emitir_ = true;
      }
      break;
    case EstadoLocal::Sonando:
      if (!enlace_.conectado()) {  // pérdida del enlace: el enlace reintenta una vez
        emitir_ = false;
        if (enlace_.estado() == EstadoEnlace::Error) {
          motivo_ = enlace_.motivo();
          estado_ = EstadoLocal::Error;
          cerrar();
        } else {
          estado_ = EstadoLocal::Conectando;
        }
        break;
      }
      {
        bool error;
        {
          std::lock_guard<std::mutex> g(mutex_);
          error = dec_ && !dec_->error().empty();
          if (error) motivo_ = dec_->error();
        }
        if (error) { estado_ = EstadoLocal::Error; cerrar(); break; }
      }
      if (agotado_ && anillo_.ocupadas() == 0) {
        uint32_t ahora = reloj_.ms();
        if (!vacio_) { vacio_ = true; vacio_desde_ = ahora; }
        else if (diferencia(ahora, vacio_desde_) >= 700) {  // deja salir la cola del altavoz
          estado_ = EstadoLocal::Terminado;
          cerrar();
        }
      }
      break;
    default:
      break;
  }
}

}  // namespace td
