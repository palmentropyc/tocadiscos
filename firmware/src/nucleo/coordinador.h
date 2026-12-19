// Decide qué suena al poner, cambiar o retirar tarjetas y al pulsar en la
// web o en BOOT. No bloquea: las órdenes de Spotify las ejecuta otra tarea
// (Ejecutor) y la fuente local avanza sola. Cada intención nueva invalida las
// anteriores; una respuesta tardía de una intención vieja nunca deja sonando
// algo que ya no se quiere.
#pragma once
#include "avisos.h"
#include "coleccion.h"
#include "local.h"
#include "spotify.h"
#include <atomic>
#include <deque>

namespace td {

struct Orden {
  uint32_t gen = 0;
  std::string uri, destino;
  Modo modo = Modo::Alternar;
  int esperas = 0;
};

struct Ejecutor {
  virtual ~Ejecutor() = default;
  virtual void encargar(const Orden& o) = 0;
  virtual bool recoger(uint32_t& gen, Resultado& r) = 0;
};

enum class Origen { Tarjeta, Web, Boton, Sistema };
enum class Fuente { Ninguna, Spotify, Local };

class Coordinador {
 public:
  static constexpr uint32_t RETIRADA_MS = 2000, PAUSA_LARGA_MS = 180000;
  // Fin de una pista de Spotify: lo que faltaba al confirmar más un margen; si
  // Spotify no dio la duración, se supone este máximo.
  static constexpr uint32_t FIN_MARGEN_MS = 3000, FIN_DESCONOCIDO_MS = 360000;
  Coordinador(Ejecutor& ejecutor, FuenteLocal& local, Avisador& avisos, Reloj& reloj);

  void coleccion(const Coleccion& c) { col_ = c; }
  void tarjeta(const std::string& uid);  // llamar al aparecer un UID nuevo
  void retirada();                       // llamar al vaciarse el lector
  uint32_t alternar(const Tarjeta& t, Origen o = Origen::Web);  // devuelve id de petición
  uint32_t boton();
  void paso();

  bool resultado(uint32_t id, Resultado& r) const;  // false mientras no termina
  bool vigente(uint32_t gen) const { return gen == intencion_.load(); }
  Fuente fuente() const { return fuente_; }
  bool activa() const { return activa_; }
  bool ocupado() const { return en_curso_ || !pasos_.empty(); }
  // Una tarjeta pidió lo que suena o está por sonar y no ha terminado.
  bool tarjetaEnCurso() const { return origen_ == Origen::Tarjeta && (activa_ || en_curso_ || esperando_local_ || !pasos_.empty()); }
  const std::string& clave() const { return clave_; }

 private:
  enum class Tipo { Spotify, LocalIniciar, LocalPausar, LocalReanudar, LocalParar };
  struct Paso {
    Tipo tipo;
    Tarjeta t;
    Modo modo = Modo::Alternar;
    int esperas = 0;
    bool ultima = false;  // usar la última pista propia al ejecutar
  };
  Ejecutor& ejecutor_;
  FuenteLocal& local_;
  Avisador& avisos_;
  Reloj& reloj_;
  Coleccion col_;
  Cambio cambio_;
  std::atomic<uint32_t> intencion_{0};
  uint32_t peticion_ = 0;  // id de la intención para la web
  Origen origen_ = Origen::Sistema;
  std::deque<Paso> pasos_;
  bool en_curso_ = false;
  Paso actual_;
  Fuente fuente_ = Fuente::Ninguna;
  bool activa_ = false, retirada_ = false, esperando_local_ = false;
  uint32_t retirada_ms_ = 0, pausa_ms_ = 0, fin_ms_ = 0;
  bool hay_fin_ = false;
  // Con una lista o álbum, el fin calculado es el de la canción en curso:
  // levanta el bloqueo, pero la tarjeta sigue en juego (quitarla pausa).
  bool lista_ = false, fin_pasado_ = false;
  uint32_t semilla_ = 0;
  const Tarjeta* alAzar();  // una ficha de Spotify al azar, o nullptr
  std::string clave_, uri_propia_, uid_;
  Tarjeta seleccion_;
  bool hay_seleccion_ = false;
  struct Hecho { uint32_t id; Resultado r; };
  std::deque<Hecho> hechos_;

  uint32_t intencion(const Tarjeta& t, Origen o, Modo m);
  void pausarActual();
  void avanzar();
  void terminar(Res r, const std::string& motivo = "");
  void alResultado(uint32_t gen, const Resultado& r);
  void vigilarLocal();
};

}  // namespace td
