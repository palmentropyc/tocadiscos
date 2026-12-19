#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "reproductor.h"
#include <new>
#include <cstdlib>
#include <cstring>
#ifdef TD_PLACA
#include <esp_heap_caps.h>
#endif
#include <cstring>

namespace td {
namespace {
constexpr size_t ENTRADA = 4096;  // > 2 fotogramas máximos de 1441 bytes
constexpr size_t BLOQUE = 2048;

size_t id3(const uint8_t* p, size_t n) {
  if (n < 10 || memcmp(p, "ID3", 3)) return 0;
  return 10 + (((size_t)(p[6] & 127) << 21) | ((size_t)(p[7] & 127) << 14) | ((size_t)(p[8] & 127) << 7) | (p[9] & 127)) +
         ((p[5] & 0x10) ? 10 : 0);
}

int16_t saturar(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; }
}  // namespace

Anillo::Anillo(size_t capacidad) : trozo_((capacidad + TROZOS) / TROZOS) { cap_ = trozo_ * TROZOS; }
static uint32_t* reservarPalabras(size_t n) {
#ifdef TD_PLACA
  void* p = heap_caps_malloc(n * 4, MALLOC_CAP_32BIT | MALLOC_CAP_EXEC);  // IRAM primero
  if (!p) p = heap_caps_malloc(n * 4, MALLOC_CAP_32BIT);
  return (uint32_t*)p;
#else
  return (uint32_t*)malloc(n * 4);
#endif
}
bool Anillo::reservar() {
  if (!listo_) {
    listo_ = true;
    for (auto& t : trozos_) {
      if (!t) t = reservarPalabras(trozo_);
      listo_ = listo_ && t;
    }
    if (!listo_) liberar();
  }
  vaciar();
  return listo_;
}
void Anillo::liberar() {
  listo_ = false;
  for (auto& t : trozos_) { free(t); t = nullptr; }
  escritura_.store(0);
  lectura_.store(0);
}
size_t Anillo::ocupadas() const {
  size_t e = escritura_.load(std::memory_order_acquire), l = lectura_.load(std::memory_order_acquire);
  return (e + cap_ - l) % cap_;
}
size_t Anillo::libres() const { return cap_ - 1 - ocupadas(); }
size_t Anillo::meter(const Muestra* m, size_t n) {
  size_t e = escritura_.load(std::memory_order_relaxed), l = lectura_.load(std::memory_order_acquire);
  if (!listo_) return 0;
  size_t libre = (l + cap_ - e - 1) % cap_, k = n < libre ? n : libre;
  for (size_t i = 0; i < k; i++) {
    uint32_t w;
    memcpy(&w, &m[i], 4);
    en((e + i) % cap_) = w;
  }
  escritura_.store((e + k) % cap_, std::memory_order_release);
  return k;
}
size_t Anillo::sacar(Muestra* m, size_t n) {
  size_t l = lectura_.load(std::memory_order_relaxed), e = escritura_.load(std::memory_order_acquire);
  if (!listo_) return 0;
  size_t hay = (e + cap_ - l) % cap_, k = n < hay ? n : hay;
  for (size_t i = 0; i < k; i++) {
    uint32_t w = en((l + i) % cap_);
    memcpy(&m[i], &w, 4);
  }
  lectura_.store((l + k) % cap_, std::memory_order_release);
  return k;
}
void Anillo::vaciar() { lectura_.store(escritura_.load(std::memory_order_acquire), std::memory_order_release); }

Analisis analizar(Bloques& b) {
  Analisis a;
  a.bytes = (uint32_t)b.tamano();
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[ENTRADA]);
  std::unique_ptr<mp3dec_t> dec(new (std::nothrow) mp3dec_t);
  if (!buf || !dec) { a.motivo = "Sin memoria para analizar el audio"; a.reintentar = true; return a; }
  mp3dec_init(dec.get());
  size_t lleno = 0, pos = 0, saltar = 0;
  bool agotado = false, primero = true;
  uint64_t muestras_ms = 0;  // suma de muestras*1000/hz
  int malos = 0;
  while (true) {
    if (!agotado && lleno - pos < ENTRADA / 2) {
      memmove(buf.get(), buf.get() + pos, lleno - pos);
      lleno -= pos;
      pos = 0;
      while (lleno < ENTRADA && !agotado) {
        size_t n = b.leer(buf.get() + lleno, ENTRADA - lleno < BLOQUE ? ENTRADA - lleno : BLOQUE);
        if (!n) agotado = true;
        lleno += n;
      }
      if (b.error()) { a.motivo = "Error de lectura"; return a; }
    }
    if (primero) {
      primero = false;
      saltar = id3(buf.get(), lleno);
    }
    if (saltar) {
      size_t k = saltar < lleno - pos ? saltar : lleno - pos;
      pos += k;
      saltar -= k;
      if (saltar && agotado) break;
      continue;
    }
    if (pos >= lleno) break;
    mp3dec_frame_info_t info{};
    int n = mp3dec_decode_frame(dec.get(), buf.get() + pos, (int)(lleno - pos), nullptr, &info);
    if (!info.frame_bytes) {
      if (agotado) { a.truncado = lleno - pos > 128; break; }
      pos = lleno;  // basura sin cabecera: pedir más
      continue;
    }
    pos += info.frame_bytes;
    if (!n) { if (++malos > 64 && !a.fotogramas) break; continue; }
    if (!a.fotogramas) { a.hz = info.hz; a.canales = info.channels; a.kbps = info.bitrate_kbps; }
    if (info.hz != a.hz || info.channels != a.canales) { a.motivo = "El formato cambia dentro del archivo"; return a; }
    a.fotogramas++;
    muestras_ms += (uint64_t)n * 1000;
  }
  if (!a.fotogramas) { a.motivo = "No es un MP3 válido"; return a; }
  a.ms = (uint32_t)(muestras_ms / a.hz);
  a.valido = true;
  return a;
}

Decodificador::Decodificador()
    : dec_(new (std::nothrow) mp3dec_t), entrada_(new (std::nothrow) uint8_t[ENTRADA]),
      pcm_(new (std::nothrow) int16_t[MINIMP3_MAX_SAMPLES_PER_FRAME]) {
#ifdef MINIMP3_SCRATCH_HEAP
  scratch_.reset(new (std::nothrow) uint8_t[sizeof(mp3dec_scratch_t)]);
#endif
}
bool Decodificador::reservado() const {
#ifdef MINIMP3_SCRATCH_HEAP
  if (!scratch_) return false;
#endif
  return dec_ && entrada_ && pcm_;
}
Decodificador::~Decodificador() = default;

void Decodificador::abrir(Bloques* b, int ganancia_pct) {
  mp3dec_init(dec_.get());
#ifdef MINIMP3_SCRATCH_HEAP
  dec_->scratch_buf = scratch_.get();
#endif
  b_ = b;
  lleno_ = pos_ = 0;
  agotado_ = truncado_ = false;
  fin_ = b == nullptr;
  error_.clear();
  ganancia_ = ganancia_pct;
  hz_ = canales_ = 0;
  muestras_ = 0;
  fase_ = 0;
  pendiente_ = 0;
  if (!b) return;
  if (rellenar()) pos_ = id3(entrada_.get(), lleno_);
  if (pos_ > lleno_) {  // etiqueta mayor que el búfer: descartar a bloques
    size_t resto = pos_ - lleno_;
    lleno_ = pos_ = 0;
    uint8_t tmp[256];
    while (resto) {
      size_t n = b_->leer(tmp, resto < sizeof tmp ? resto : sizeof tmp);
      if (!n) { agotado_ = true; break; }
      resto -= n;
    }
  }
}

bool Decodificador::rellenar() {
  if (agotado_ || lleno_ - pos_ >= ENTRADA / 2) return true;
  memmove(entrada_.get(), entrada_.get() + pos_, lleno_ - pos_);
  lleno_ -= pos_;
  pos_ = 0;
  while (lleno_ < ENTRADA && !agotado_) {
    size_t n = b_->leer(entrada_.get() + lleno_, ENTRADA - lleno_ < BLOQUE ? ENTRADA - lleno_ : BLOQUE);
    if (!n) agotado_ = true;
    lleno_ += n;
  }
  if (b_->error()) { error_ = "Error de lectura"; fin_ = true; return false; }
  return true;
}

bool Decodificador::descodificar() {
  for (int intentos = 0; intentos < 8; intentos++) {
    if (!rellenar()) return false;
    if (pos_ >= lleno_) { fin_ = true; if (!muestras_) error_ = "No es un MP3 válido"; return false; }
    mp3dec_frame_info_t info{};
    int n = mp3dec_decode_frame(dec_.get(), entrada_.get() + pos_, (int)(lleno_ - pos_), pcm_.get(), &info);
    if (!info.frame_bytes) {
      if (agotado_) { truncado_ = lleno_ - pos_ > 128; fin_ = true; if (!muestras_) error_ = "No es un MP3 válido"; return false; }
      pos_ = lleno_;
      continue;
    }
    pos_ += info.frame_bytes;
    if (!n) continue;
    if (!hz_) { hz_ = info.hz; canales_ = info.channels; }
    if (info.hz != hz_ || info.channels != canales_) { error_ = "El formato cambia dentro del archivo"; fin_ = true; return false; }
    muestras_ += n;
    pendiente_ = n;
    return true;
  }
  return true;  // sólo basura en este tramo: se seguirá en el siguiente paso
}

bool Decodificador::volcar(Anillo& a) {
  // remuestreo lineal a 44,1 kHz con ganancia en Q8, en tramos de 128
  const uint32_t paso = (uint32_t)(((uint64_t)hz_ << 16) / SALIDA_HZ);
  const int32_t g = ganancia_ * 256 / 100;
  Muestra tramo[128];
  while (pendiente_) {
    size_t libres = a.libres();
    if (!libres) return false;
    size_t k = 0, max = libres < 128 ? libres : 128;
    while (k < max && (fase_ >> 16) < (uint32_t)pendiente_) {
      uint32_t i = fase_ >> 16, f = fase_ & 0xFFFF;
      int32_t l0, r0, l1, r1;
      bool hay = i + 1 < (uint32_t)pendiente_;
      if (canales_ == 2) {
        l0 = pcm_[2 * i]; r0 = pcm_[2 * i + 1];
        l1 = hay ? pcm_[2 * i + 2] : l0; r1 = hay ? pcm_[2 * i + 3] : r0;
      } else {
        l0 = r0 = pcm_[i];
        l1 = r1 = hay ? pcm_[i + 1] : l0;
      }
      int32_t l = l0 + (((l1 - l0) * (int32_t)f) >> 16), r = r0 + (((r1 - r0) * (int32_t)f) >> 16);
      tramo[k++] = {saturar(l * g >> 8), saturar(r * g >> 8)};
      fase_ += paso;
    }
    a.meter(tramo, k);
    if ((fase_ >> 16) >= (uint32_t)pendiente_) {
      fase_ -= (uint32_t)pendiente_ << 16;
      pendiente_ = 0;
    }
  }
  return true;
}

bool Decodificador::paso(Anillo& a) {
  if (fin()) return false;
  for (int fotogramas = 0; fotogramas < 4; fotogramas++) {
    if (!volcar(a)) return true;  // anillo lleno
    if (fin_) return false;
    if (!descodificar()) return !fin();
  }
  return true;
}

}  // namespace td
