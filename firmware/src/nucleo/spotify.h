// Cliente de Spotify Connect, portado de main.py y radio.py. La placa aporta
// el transporte HTTPS; aquí solo hay lógica, comprobable con un doble.
#pragma once
#include "interfaces.h"
#include <functional>

namespace td {

struct RespuestaHttp {
  int codigo = 0;  // 0 = sin red o TLS fallido
  std::string cuerpo;
};

struct Http {
  virtual ~Http() = default;
  // tipo vacío = sin cuerpo. token vacío = sin Authorization.
  virtual RespuestaHttp pedir(const char* host, const char* metodo, const std::string& ruta, const std::string& token,
                              const std::string& cuerpo, const char* tipo) = 0;
};

// Seguir y Azar (botón): pausar si algo suena en el destino; reanudar si está
// pausado a medias; si no, Seguir pone el artista de la última canción y
// Azar, o Seguir sin artista conocido, la uri de reserva.
enum class Modo { Alternar, Iniciar, Reanudar, Pausar, Liberar, Seguir, Azar };
enum class Res { Sonando, Pausado, Nada, Bloqueada, SinConfirmar, Error, Cancelada };
const char* nombre(Res r);

struct Resultado {
  Res r = Res::Nada;
  std::string motivo;
  long restante_ms = -1;  // con Sonando: lo que falta de la pista, si se sabe
  std::string uri;        // con Seguir y Azar: lo que se ha puesto a sonar
};

struct Actual {
  std::string id, title, artist;
  bool playing = false;
};

class Spotify {
 public:
  Spotify(Http& http, Almacen& almacen, Reloj& reloj) : http_(http), almacen_(almacen), reloj_(reloj) {}
  // vigente() se consulta justo antes de enviar play o pausa: si la orden ya
  // no corresponde (tarjeta retirada o sustituida) no se envía nada.
  // Liberar: pausar lo que suene en el destino, aunque no sea nuestro, para
  // dejarlo libre al audio local; si no suena nada, no hay destino o red, Nada.
  // Si en la cuenta suena otra cosa, reproducir la sustituye (la tarjeta
  // manda) y Pausar no la toca (devuelve Nada). uri puede ser una canción o
  // una lista o álbum (spotify:playlist:…, spotify:album:…).
  Resultado accion(const std::string& uri, Modo modo, const std::string& destino, int esperas_destino = 0,
                   std::function<bool()> vigente = nullptr);
  bool dispositivos(std::vector<std::string>& nombres, std::string& error);
  bool actual(Actual& a, std::string& error);
  // Llamar en reposo (cada minuto): renueva el token antes de que caduque y
  // busca el identificador del Echo, para que una tarjeta solo pague el play.
  void mantener(const std::string& destino);
  void olvidarToken() { token_.clear(); }
  // Cuenta del lugar actual. Cambiarla descarta el token y lo recordado.
  void archivo(const std::string& nombre) {
    if (nombre == archivo_) return;
    archivo_ = nombre;
    token_.clear();
    dest_id_.clear();
    hay_propia_ = false;
  }
  const std::string& archivo() const { return archivo_; }

  // Inicio de sesión desde el móvil (PKCE). Spotify redirige a 127.0.0.1,
  // que en el móvil da error: se pega aquí la dirección de esa página.
  // aleatorio: al menos 32 caracteres hexadecimales de una fuente aleatoria.
  static constexpr const char* REDIRECCION = "http://127.0.0.1:8989/login";
  std::string iniciarAcceso(const std::string& cliente, const std::string& aleatorio, const std::string& destino);
  bool terminarAcceso(const std::string& pegado, std::string& error);

 private:
  Http& http_;
  Almacen& almacen_;
  Reloj& reloj_;
  std::string token_, archivo_ = "auth.json";
  uint32_t caduca_ = 0, fallo_ = 0;
  bool hay_caducidad_ = false, hay_fallo_ = false;
  int ultimo_codigo_ = 0;
  // Identificador del Echo, para no pedir la lista de dispositivos cada vez.
  std::string dest_nombre_, dest_id_;
  // Último contenido propio (canción, lista o álbum): si está pausado, se
  // reanuda en su sitio sin preguntar a Spotify; si suena, sí se pregunta,
  // para no reiniciarlo. En una lista, propia_pista_ es la canción en curso.
  std::string propia_uri_, propia_pista_;
  long propia_pos_ = 0;
  bool hay_propia_ = false, propia_sonando_ = false;
  std::string artista_;  // artista de la última canción vista, para Seguir
  std::string verificador_, estado_, cliente_, destino_;
  uint32_t acceso_desde_ = 0;
  bool renovar(std::string& error);
  int api(const char* metodo, const std::string& ruta, const std::string& cuerpo, std::string& respuesta, std::string& error);
  bool buscarDestino(const std::string& nombre, std::string& id, std::string& error);
  bool destino(const std::string& nombre, int esperas, std::string& id, std::string& error);
  bool ordenar(bool pausa, const std::string& nombre, int esperas, std::string& dest, const std::string& cuerpo,
               std::string& error);
  Resultado confirmar(const std::string& uri, const std::string& dest, bool pausa, bool ajena);
  bool estado(const std::string& dest, const std::string& uri, bool& mismo, bool& sonando, bool& en_destino, long& posicion,
              std::string& error, long* duracion = nullptr, std::string* pista = nullptr, std::string* autor = nullptr);
  Resultado seguir(const std::string& reserva, bool artista, const std::string& nombre, int esperas, std::string& dest,
                   std::function<bool()> vigente);
};

std::string codificar(const std::string& v);

}  // namespace td
