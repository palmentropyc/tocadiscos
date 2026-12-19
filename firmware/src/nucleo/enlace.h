// Política del enlace A2DP con un único altavoz elegido explícitamente.
// - Nunca conecta al primer dispositivo visible: solo a la dirección guardada
//   en bt.json, elegida desde Ajustes entre los encontrados.
// - Las claves de vínculo las guarda Bluedroid en NVS y sobreviven a los
//   reinicios. Al terminar se desconecta sin borrarlas.
// - Reintentos limitados y motivos de fallo sin identificadores.
// La placa traduce los eventos de la pila Bluetooth a llamadas al*.
#pragma once
#include <functional>
#include "interfaces.h"
#include <array>

namespace td {

using Direccion = std::array<uint8_t, 6>;

struct RadioBt {
  virtual ~RadioBt() = default;
  virtual bool conectar(const Direccion& d) = 0;
  virtual void desconectar() = 0;
  virtual void explorar(bool activo) = 0;
  virtual void olvidarVinculo(const Direccion& d) = 0;
};

enum class EstadoEnlace { Libre, Conectando, Esperando, Conectado, Explorando, Error };

struct Encontrado {
  std::string nombre;
  Direccion dir;
  int rssi;
  std::string corto() const;  // últimos 4 dígitos, suficiente para distinguir
};

class Enlace {
 public:
  static constexpr int INTENTOS = 3;
  static constexpr uint32_t ESPERA_CONEXION = 12000, PAUSA_REINTENTO = 2000, EXPLORACION = 30000;
  Enlace(RadioBt& radio, Almacen& almacen, Reloj& reloj);

  bool emparejado() const { return hay_destino_; }
  const std::string& nombreDestino() const { return nombre_; }
  EstadoEnlace estado() const { return estado_; }
  const std::string& motivo() const { return motivo_; }
  bool conectado() const { return estado_ == EstadoEnlace::Conectado; }
  bool audioActivo() const { return audio_; }
  int perdidas() const { return perdidas_; }

  bool solicitar();  // false si no hay altavoz emparejado
  void liberar();    // desconecta conservando las claves
  void paso();

  bool explorar();
  void pararExploracion();
  const std::vector<Encontrado>& encontrados() const { return encontrados_; }
  bool elegir(size_t indice, std::string& error);  // guarda y conecta para crear el vínculo
  void olvidar();
  // Archivo del altavoz del lugar actual (bt-<lugar>.json). Si cambia el
  // destino, suelta la conexión. compartido(d): otro lugar usa ese altavoz y
  // sus claves de vínculo no se borran.
  void archivo(const std::string& nombre);
  std::function<bool(const Direccion&)> compartido;

  // Eventos de la pila
  void alConectar();
  void alDesconectar();
  void alAudio(bool iniciado);
  void alFalloAutenticacion();
  void alEncontrar(const std::string& nombre, const Direccion& d, int rssi);
  // ¿Aceptar esta dirección durante la exploración? Solo la elegida.
  bool aceptar(const Direccion& d) const { return hay_destino_ && querido_ && d == destino_; }

 private:
  RadioBt& radio_;
  Almacen& almacen_;
  Reloj& reloj_;
  Direccion destino_{};
  std::string nombre_, motivo_, archivo_ = "bt.json";
  bool hay_destino_ = false, querido_ = false, audio_ = false;
  EstadoEnlace estado_ = EstadoEnlace::Libre;
  int intentos_ = 0, fallos_auth_ = 0, perdidas_ = 0;
  uint32_t plazo_ = 0, inicio_exploracion_ = 0;
  std::vector<Encontrado> encontrados_;
  void intentar();
  void fallar(const char* motivo);
  void cargar();
  void olvidarVinculo(const Direccion& d) { if (!compartido || !compartido(d)) radio_.olvidarVinculo(d); }
};

std::string aHex(const Direccion& d);
bool deHex(const std::string& s, Direccion& d);

}  // namespace td
