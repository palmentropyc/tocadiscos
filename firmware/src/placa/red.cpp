#include "red.h"
#include <algorithm>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

extern const char roots_pem[] asm("_binary_roots_pem_start");

namespace td {

bool conectarWifi(Lugares& lugares, uint32_t espera_ms, bool& cambio) {
  static bool mdns = false;
  cambio = false;
  if (WiFi.status() == WL_CONNECTED) return true;
  if (lugares.redes().empty()) return false;
  int n = WiFi.scanNetworks(false, false);
  std::vector<std::pair<int, std::string>> vistas;
  for (int i = 0; i < n; i++) vistas.push_back({WiFi.RSSI(i), WiFi.SSID(i).c_str()});
  WiFi.scanDelete();
  std::sort(vistas.begin(), vistas.end(), [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.first > b.first; });
  std::vector<std::string> visibles;
  for (auto& v : vistas) visibles.push_back(v.second);
  Red red;
  if (!lugares.elegir(visibles, red, cambio)) return false;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("tocadiscos");
  WiFi.setAutoReconnect(true);
  WiFi.begin(red.ssid.c_str(), red.clave.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < espera_ms) delay(100);
  if (WiFi.status() != WL_CONNECTED) return false;
  if (!mdns && MDNS.begin("tocadiscos")) {
    MDNS.addService("http", "tcp", 80);
    mdns = true;
  }
  return true;
}

bool horaValida() { return time(nullptr) > 1767225600; }  // 2026-01-01

bool sincronizarHora(uint32_t espera_ms) {
  if (horaValida()) return true;
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "time.cloudflare.com", "pool.ntp.org", "time.google.com");
  uint32_t t0 = millis();
  while (!horaValida() && millis() - t0 < espera_ms) delay(100);
  return horaValida();
}

// Espera datos cediendo el procesador: readStringUntil sondea sin pausa y
// dispara el watchdog del núcleo 0 si el servidor tarda.
static bool esperarDatos(WiFiClientSecure& c, uint32_t ms) {
  uint32_t t0 = millis();
  while (!c.available()) {
    if (!c.connected() || millis() - t0 > ms) return false;
    delay(5);
  }
  return true;
}

RespuestaHttp HttpTls::pedir(const char* host, const char* metodo, const std::string& ruta, const std::string& token,
                             const std::string& cuerpo, const char* tipo) {
  RespuestaHttp r;
  if (WiFi.status() != WL_CONNECTED || !horaValida()) return r;
  WiFiClientSecure c;
  c.setCACert(roots_pem);
  c.setTimeout(10);
  // WiFiClientSecure guarda su propio _timeout; el de Stream, que usan
  // readStringUntil y readBytes, se queda en 1 s si no se fija aparte.
  c.Stream::setTimeout(10000);
  c.setHandshakeTimeout(12);
  uint32_t t0 = millis();
  if (!c.connect(host, 443)) {
    char e[100] = "";
    int n = c.lastError(e, sizeof e);
    Serial.printf("TLS %s: conexión fallida %d %s (heap %u bloque %u)\n", host, n, e, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    return r;
  }
  uint32_t t_con = millis() - t0;
  std::string req = std::string(metodo) + " " + ruta + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\nUser-Agent: tocadiscos\r\n";
  if (!token.empty()) req += "Authorization: Bearer " + token + "\r\n";
  if (std::string(metodo) != "GET") {
    if (tipo && *tipo) req += std::string("Content-Type: ") + tipo + "\r\n";
    req += "Content-Length: " + std::to_string(cuerpo.size()) + "\r\n";
  }
  req += "\r\n";
  req += cuerpo;
  if (c.write((const uint8_t*)req.data(), req.size()) != req.size()) {
    Serial.printf("TLS %s: envío fallido\n", host);
    c.stop();
    return r;
  }
  if (!esperarDatos(c, 10000)) {
    Serial.printf("TLS %s: sin respuesta en 10 s\n", host);
    c.stop();
    return r;
  }
  String linea = c.readStringUntil('\n');
  int sp = linea.indexOf(' ');
  if (sp < 0) {
    Serial.printf("TLS %s: sin respuesta (%u bytes)\n", host, linea.length());
    c.stop();
    return r;
  }
  int codigo = linea.substring(sp + 1).toInt();
  uint32_t t_tls = millis() - t0;
  long largo = -1;
  bool trozos = false;
  while (c.connected() || c.available()) {
    String h = c.readStringUntil('\n');
    h.trim();
    if (!h.length()) break;
    h.toLowerCase();
    if (h.startsWith("content-length:")) largo = h.substring(15).toInt();
    if (h.startsWith("transfer-encoding:") && h.indexOf("chunked") > 0) trozos = true;
  }
  const size_t MAX = 65536;
  if (codigo == 200) {
    if (trozos) {
      while (true) {
        String t = c.readStringUntil('\n');
        long n = strtol(t.c_str(), nullptr, 16);
        if (n <= 0 || r.cuerpo.size() + n > MAX) break;
        size_t antes = r.cuerpo.size();
        r.cuerpo.resize(antes + n);
        if (c.readBytes(&r.cuerpo[antes], n) != (size_t)n) { r.cuerpo.clear(); break; }
        c.readStringUntil('\n');
      }
    } else if (largo >= 0 && (size_t)largo <= MAX) {
      r.cuerpo.resize(largo);
      if (largo && c.readBytes(&r.cuerpo[0], largo) != (size_t)largo) r.cuerpo.clear();
    } else {
      while ((c.connected() || c.available()) && r.cuerpo.size() < MAX) {
        int b = c.read();
        if (b < 0) { delay(2); continue; }
        r.cuerpo += (char)b;
      }
    }
  }
  c.stop();
  Serial.printf("[%lu] %s %s%s -> %d: conexión %u ms, respuesta %u ms, total %lu ms\n", (unsigned long)millis(), metodo, host, ruta.substr(0, 40).c_str(), codigo, (unsigned)t_con, (unsigned)(t_tls - t_con), (unsigned long)(millis() - t0));
  r.codigo = codigo;
  return r;
}

}  // namespace td
