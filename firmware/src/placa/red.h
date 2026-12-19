#pragma once
#include "nucleo/lugares.h"
#include "nucleo/spotify.h"

namespace td {

// Busca las redes visibles y se conecta a la conocida más intensa; su lugar
// pasa a ser el actual (cambio = true si era otro).
bool conectarWifi(Lugares& lugares, uint32_t espera_ms, bool& cambio);
bool sincronizarHora(uint32_t espera_ms);
bool horaValida();

// HTTPS con las raíces de roots.pem, HTTP/1.1 y Connection: close como radio.py.
class HttpTls : public Http {
 public:
  RespuestaHttp pedir(const char* host, const char* metodo, const std::string& ruta, const std::string& token,
                      const std::string& cuerpo, const char* tipo) override;
};

}  // namespace td
