#include "bt.h"
#include <Arduino.h>
#include <BluetoothA2DPSource.h>
#include <esp_coexist.h>
#include <esp_gap_bt_api.h>
#include <cstring>

namespace td {
namespace {

enum TipoEvento : uint8_t { CONECTADO, DESCONECTADO, AUDIO_SI, AUDIO_NO, AUTH_MAL, ENCONTRADO };
struct EventoBt {
  TipoEvento tipo;
  int8_t rssi;
  uint8_t dir[6];
  char nombre[41];
};

BluetoothA2DPSource a2dp;
QueueHandle_t cola = nullptr;
SesionLocal* sesion_ = nullptr;

void meter(const EventoBt& e) {
  if (cola) xQueueSend(cola, &e, 0);
}

void meter(TipoEvento t) {
  EventoBt e{};
  e.tipo = t;
  meter(e);
}

bool encontrado(const char* nombre, esp_bd_addr_t dir, int rssi) {
  EventoBt e{};
  e.tipo = ENCONTRADO;
  e.rssi = (int8_t)rssi;
  memcpy(e.dir, dir, 6);
  strncpy(e.nombre, nombre ? nombre : "", sizeof e.nombre - 1);
  meter(e);
  return false;  // nunca conectar por estar visible
}

int32_t datos(Frame* f, int32_t n) {
  if (!f || n <= 0) return 0;
  if (sesion_) sesion_->leer((Muestra*)f, n);
  else memset((void*)f, 0, n * sizeof(Frame));
  return n;
}

void conexion(esp_a2d_connection_state_t s, void*) {
  if (s == ESP_A2D_CONNECTION_STATE_CONNECTED) meter(CONECTADO);
  else if (s == ESP_A2D_CONNECTION_STATE_DISCONNECTED) meter(DESCONECTADO);
}

void audio(esp_a2d_audio_state_t s, void*) {
  bool suena = s == ESP_A2D_AUDIO_STATE_STARTED;
  // wifi y Bluetooth comparten antena. Con el reparto equilibrado, la cola
  // A2DP se llena y Bluedroid tira tramas: se oyen saltitos. Mientras suena
  // audio de la placa manda el Bluetooth; la web solo va más lenta.
  esp_coex_preference_set(suena ? ESP_COEX_PREFER_BT : ESP_COEX_PREFER_BALANCE);
  meter(suena ? AUDIO_SI : AUDIO_NO);
}

void autenticacion(bool ok) {
  if (!ok) meter(AUTH_MAL);
}

}  // namespace

void RadioA2dp::iniciar(SesionLocal* sesion, const std::string& nombre) {
  sesion_ = sesion;
  cola = xQueueCreate(24, sizeof(EventoBt));
  a2dp.set_start_idle(true);
  a2dp.set_reset_ble(true);  // devuelve al heap la memoria del controlador reservada para BLE
  a2dp.set_auto_reconnect(false);
  a2dp.set_valid_cod_service(0xffff);
  static std::string local;  // la biblioteca guarda el puntero
  local = nombre;
  a2dp.set_local_name(local.c_str());
  a2dp.set_ssid_callback(encontrado);
  a2dp.set_data_callback_in_frames(datos);
  a2dp.set_on_connection_state_changed(conexion);
  a2dp.set_on_audio_state_changed(audio);
  a2dp.set_auth_callback(autenticacion);
  a2dp.start();
}

bool RadioA2dp::conectar(const Direccion& d) {
  esp_bd_addr_t a;
  memcpy(a, d.data(), 6);
  return a2dp.connect_target(a);
}

void RadioA2dp::desconectar() { a2dp.disconnect(); }
void RadioA2dp::explorar(bool activo) { a2dp.start_scan(activo); }

void RadioA2dp::olvidarVinculo(const Direccion& d) {
  esp_bd_addr_t a;
  memcpy(a, d.data(), 6);
  esp_bt_gap_remove_bond_device(a);
}

int RadioA2dp::estadoPila() { return a2dp.app_state(); }
int RadioA2dp::vinculados() { return esp_bt_gap_get_bond_device_num(); }

void RadioA2dp::entregar(Enlace& enlace) {
  EventoBt e;
  while (cola && xQueueReceive(cola, &e, 0) == pdTRUE) {
    switch (e.tipo) {
      case CONECTADO: enlace.alConectar(); break;
      case DESCONECTADO: enlace.alDesconectar(); break;
      case AUDIO_SI: enlace.alAudio(true); break;
      case AUDIO_NO: enlace.alAudio(false); break;
      case AUTH_MAL: enlace.alFalloAutenticacion(); break;
      case ENCONTRADO: {
        Direccion d;
        memcpy(d.data(), e.dir, 6);
        enlace.alEncontrar(e.nombre, d, e.rssi);
        break;
      }
    }
  }
}

}  // namespace td
