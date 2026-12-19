#include "pn532.h"
#include <cstring>

namespace td {

void Pn532::io(const uint8_t* salida, size_t n, uint8_t* entrada, size_t m) {
  bus_.seleccionar(true);
  bus_.esperarUs(20);
  bus_.escribir(salida, n);
  if (m) bus_.leer(entrada, m);
  bus_.seleccionar(false);
  bus_.esperarUs(30);
}

bool Pn532::recibir(uint8_t* d, size_t n) {
  static const uint8_t estado = 0x02, lectura = 0x03;
  for (int i = 0; i < 75; i++) {
    uint8_t listo = 0;
    io(&estado, 1, &listo, 1);
    if (listo == 0x01) { io(&lectura, 1, d, n); return true; }
    bus_.dormirMs(2);
  }
  return false;
}

bool Pn532::orden(uint8_t codigo, const uint8_t* params, size_t n, uint8_t* resp, size_t& largo) {
  uint8_t trama[64];
  size_t len = n + 2;
  if (len + 8 > sizeof trama) return false;
  trama[0] = 0x01; trama[1] = 0; trama[2] = 0; trama[3] = 0xff;
  trama[4] = (uint8_t)len; trama[5] = (uint8_t)(-(int)len);
  trama[6] = 0xd4; trama[7] = codigo;
  memcpy(trama + 8, params, n);
  uint8_t suma = 0;
  for (size_t i = 6; i < 8 + n; i++) suma += trama[i];
  trama[8 + n] = (uint8_t)(-suma);
  trama[9 + n] = 0;
  io(trama, 10 + n);
  uint8_t ack[6];
  static const uint8_t ACK[6] = {0, 0, 0xff, 0, 0xff, 0};
  if (!recibir(ack, 6) || memcmp(ack, ACK, 6)) return false;
  uint8_t r[64];
  if (!recibir(r, 64)) return false;
  uint8_t l = r[3];
  if (r[0] || r[1] || r[2] != 0xff || l < 2 || l > 57 || (uint8_t)(l + r[4]) || r[5] != 0xd5 || r[6] != codigo + 1) return false;
  uint8_t s = 0;
  for (int i = 5; i < 6 + l; i++) s += r[i];
  if (s) return false;
  largo = l - 2;
  memcpy(resp, r + 7, largo);
  return true;
}

bool Pn532::iniciar() {
  bus_.seleccionar(true);
  bus_.dormirMs(5);
  bus_.seleccionar(false);
  uint8_t r[60];
  size_t n;
  if (!orden(0x02, nullptr, 0, r, n) || !n || r[0] != 0x32) return false;
  ver_ = n > 1 ? r[1] : 0;
  rev_ = n > 2 ? r[2] : 0;
  static const uint8_t sam[] = {0x01, 0x14, 0x01}, reintentos[] = {0x05, 0xff, 0x01, 0x00};
  return orden(0x14, sam, 3, r, n) && orden(0x32, reintentos, 4, r, n);
}

Lectura Pn532::leer(std::string& uid) {
  static const uint8_t lista[] = {0x01, 0x00};
  uint8_t r[60];
  size_t n;
  if (!orden(0x4a, lista, 2, r, n) || !n) return Lectura::Error;
  if (!r[0]) return Lectura::Nada;
  if (n < 6 || (r[5] != 4 && r[5] != 7 && r[5] != 10) || n < (size_t)(6 + r[5])) return Lectura::Error;
  static const char x[] = "0123456789ABCDEF";
  uid.clear();
  for (int i = 0; i < r[5]; i++) { uid += x[r[6 + i] >> 4]; uid += x[r[6 + i] & 15]; }
  return Lectura::Tarjeta;
}

bool Sondeo::iniciar() {
  ok_ = lector_.iniciar();
  reintento_ = reloj_.ms();
  return ok_;
}

Sondeo::Cambio Sondeo::paso() {
  Cambio c;
  uint32_t ahora = reloj_.ms();
  if (!ok_) {
    if (!reintento_ || diferencia(ahora, reintento_) < (int32_t)espera_) return c;
    reintento_ = ahora;
    reinicios_++;
    if (lector_.iniciar()) { ok_ = true; seguidos_ = 0; espera_ = 1000; }
    else if (espera_ < 60000) espera_ *= 2;
    return c;
  }
  if (diferencia(ahora, ultimo_) < (int32_t)INTERVALO) return c;
  ultimo_ = ahora;
  std::string uid;
  Lectura l = lector_.leer(uid);
  if (l == Lectura::Error) {
    fallos_totales_++;
    if (++seguidos_ > 5) { ok_ = false; reintento_ = ahora; }
    return c;  // un fallo no es una retirada
  }
  seguidos_ = 0;
  if (l == Lectura::Nada) {
    if (uid_.empty() || ++vacias_ < VACIAS) return c;
    uid.clear();
  }
  vacias_ = 0;
  if (uid != uid_) { uid_ = uid; c.hay = true; c.uid = uid; }
  return c;
}

}  // namespace td
