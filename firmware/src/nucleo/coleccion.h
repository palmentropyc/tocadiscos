// Colección de tarjetas. Formato v2 con fuente Spotify o local. Acepta el
// formato v1 del firmware MicroPython (sin "v" ni "src") y lo migra sin
// cambiar títulos, UIDs, artistas, destino ni identificadores de pista, que
// son la clave de las portadas guardadas en el navegador.
#pragma once
#include <string>
#include <vector>

namespace td {

struct Tarjeta {
  std::string src;  // "spotify" o "local"
  std::string id;   // 22 caracteres de Spotify o nombre del audio local
  std::string title, artist, uid;
  std::string tipo = "track";  // Spotify: "track", "playlist" o "album"
  std::string clave() const { return src + ":" + id; }
  std::string uri() const { return "spotify:" + tipo + ":" + id; }
  bool lista() const { return !local() && tipo != "track"; }
  bool local() const { return src == "local"; }
};

struct Coleccion {
  std::string echo;     // nombre del altavoz en Spotify Connect
  bool avisos = true;   // permitir silenciar el zumbador
  int ganancia = 70;    // % aplicado al audio local, 10–100
  // Al quitar la tarjeta: "pausa" (se pausa a los 2 s), "entera" (la canción
  // sigue hasta el final) o "bloqueo" (sigue y las demás tarjetas se ignoran
  // hasta que acabe o se pare desde la web o el botón).
  std::string al_retirar = "pausa";
  // Botón: "seguir" (pausa, reanuda o sigue con el mismo artista), "azar"
  // (pausa, reanuda o una ficha al azar), "alternar" (pausa y reanuda la
  // última ficha) o "nada".
  std::string boton = "seguir";
  std::vector<Tarjeta> cards;
  const Tarjeta* porUid(const std::string& uid) const;
  const Tarjeta* porClave(const std::string& src, const std::string& id) const;
};

constexpr size_t MAX_TARJETAS = 60;
constexpr size_t MAX_CONFIG = 18000;

bool idLocalValido(const std::string& id);
bool desdeJson(const std::string& json, Coleccion& salida, std::string& error);
std::string aJson(const Coleccion& c);
std::string revision(const Coleccion& c);
Coleccion porDefecto();

}  // namespace td
