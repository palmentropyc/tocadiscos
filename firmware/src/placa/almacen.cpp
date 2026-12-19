#include "almacen.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <sys/stat.h>
#include <SD.h>
#include <SPI.h>
#include "nucleo/reproductor.h"

namespace td {
namespace {

class ArchivoFs : public Bloques {
 public:
  explicit ArchivoFs(File f, std::atomic<int>* abiertos = nullptr) : f_(f), n_(f.size()), abiertos_(abiertos) {
    if (abiertos_) ++*abiertos_;
  }
  ~ArchivoFs() override {
    f_.close();
    if (abiertos_) --*abiertos_;
  }
  size_t leer(uint8_t* d, size_t n) override {
    if (error_) return 0;
    size_t r = f_.read(d, n);
    pos_ += r;
    if (!r && pos_ < n_) error_ = true;
    return r;
  }
  size_t tamano() override { return n_; }
  bool error() override { return error_; }

 private:
  File f_;
  size_t n_, pos_ = 0;
  std::atomic<int>* abiertos_;
  bool error_ = false;
};

SPIClass hspi(HSPI);

std::string ruta(const std::string& n) { return "/" + n; }

}  // namespace

bool AlmacenLfs::iniciar() {
  if (!LittleFS.begin(true)) return false;
  LittleFS.mkdir("/a");
  // restos de escrituras o subidas interrumpidas: la versión válida sigue intacta
  for (const char* dir : {"/", "/a"}) {
    File d = LittleFS.open(dir);
    std::vector<std::string> restos;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      std::string n = f.path();
      if (n.size() > 4 && (n.compare(n.size() - 4, 4, ".new") == 0 || n.compare(n.size() - 4, 4, ".tmp") == 0)) restos.push_back(n);
    }
    for (auto& n : restos) LittleFS.remove(n.c_str());
  }
  return true;
}

bool AlmacenLfs::leer(const std::string& nombre, std::string& datos) {
  File f = LittleFS.open(ruta(nombre).c_str(), "r");
  if (!f || f.isDirectory() || f.size() > 65536) return false;
  datos.resize(f.size());
  size_t n = f.read((uint8_t*)&datos[0], datos.size());
  f.close();
  return n == datos.size();
}

bool AlmacenLfs::escribir(const std::string& nombre, const std::string& datos) {
  std::string tmp = ruta(nombre + ".new");
  File f = LittleFS.open(tmp.c_str(), "w");
  if (!f) return false;
  size_t n = f.write((const uint8_t*)datos.data(), datos.size());
  f.close();
  if (n != datos.size()) { LittleFS.remove(tmp.c_str()); return false; }
  return LittleFS.rename(tmp.c_str(), ruta(nombre).c_str());  // lfs_rename sustituye de forma atómica
}

bool AlmacenLfs::borrar(const std::string& nombre) { return LittleFS.remove(ruta(nombre).c_str()); }
uint32_t AlmacenLfs::total() { return LittleFS.totalBytes(); }
uint32_t AlmacenLfs::usado() { return LittleFS.usedBytes(); }

bool MediosFs::iniciarSd() {
  hspi.begin(14, 32, 13, 26);
  // 5 archivos abiertos: el que suena, y los de una lista desde la web y otra
  // desde la consola (dos cada una al pasar de un archivo al siguiente). Sin
  // caché por archivo (sdkconfig) cada hueco ocupa unos pocos bytes.
  sd_ = SD.begin(26, hspi, 10000000, "/sd", 5);
  if (!sd_) hspi.end();
  return sd_;
}

void MediosFs::revisarSd(bool forzar) {
  std::lock_guard<std::recursive_mutex> g(m_);
  if (sd_abiertos_ > 0) return;
  struct stat st;
  if (!forzar) {
    if (sd_ && stat("/sd/mp3", &st) == 0) return;
    if (sd_revisada_ && millis() - sd_revisada_ < 10000) return;
  }
  uint32_t t0 = millis();
  if (sd_) { SD.end(); hspi.end(); sd_ = false; }
  iniciarSd();
  sd_revisada_ = millis() ? millis() : 1;
  Serial.printf("microSD: montaje %d en %u ms\n", sd_, (unsigned)(sd_revisada_ - t0));
}

Bloques* MediosFs::abrir(const std::string& id) {
  if (!idLocalValido(id)) return nullptr;
  std::string a = "/a/" + id + ".mp3";
  struct stat st;  // stat y no exists(): exists() abre el archivo y deja un aviso de «no existe» en el puerto serie
  File f = stat(("/littlefs" + a).c_str(), &st) == 0 ? LittleFS.open(a.c_str(), "r") : File();
  if (f) return f.isDirectory() ? nullptr : new ArchivoFs(f);
  std::lock_guard<std::recursive_mutex> g(m_);
  std::string r = "/mp3/" + id + ".mp3";
  revisarSd();
  if (sd_ && stat(("/sd" + r).c_str(), &st) != 0 && sd_abiertos_ == 0) revisarSd(true);  // tarjeta cambiada en marcha
  if (!sd_ || stat(("/sd" + r).c_str(), &st) != 0) return nullptr;
  f = SD.open(r.c_str(), "r");
  if (!f || f.isDirectory()) return nullptr;
  return new ArchivoFs(f, &sd_abiertos_);
}

void MediosFs::cerrar(Bloques* b) { delete b; }

uint32_t MediosFs::libre() { return LittleFS.totalBytes() - LittleFS.usedBytes(); }

std::vector<AudioInfo> MediosFs::listar(Almacen& cache) {
  std::lock_guard<std::recursive_mutex> g(m_);
  revisarSd();
  std::vector<AudioInfo> v;
  JsonDocument c, nueva;
  std::string s;
  if (cache.leer("audios.json", s)) deserializeJson(c, s);
  bool cambios = false;
  auto mirar = [&](fs::FS& fs, const char* dir) {
    File d = fs.open(dir);
    if (!d) return;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      std::string n = f.name();
      size_t p = n.rfind('/');
      if (p != std::string::npos) n = n.substr(p + 1);
      if (n.size() < 5 || n.compare(n.size() - 4, 4, ".mp3")) continue;
      AudioInfo a;
      a.id = n.substr(0, n.size() - 4);
      if (!idLocalValido(a.id)) continue;
      a.bytes = f.size();
      f.close();
      JsonObject e = c[a.id];
      // Cachés de versiones anteriores guardaban como no válido un análisis
      // que falló por falta de memoria: se repite.
      bool guardar = true;
      if (!e.isNull() && e["b"] == a.bytes && (e["ok"] | false || strncmp(e["m"] | "", "Sin memoria", 11) != 0)) {
        a.ms = e["ms"]; a.hz = e["hz"]; a.canales = e["ch"]; a.valido = e["ok"]; a.motivo = e["m"] | "";
      } else {
        Bloques* b = abrir(a.id);
        if (b) {
          Analisis an = analizar(*b);
          cerrar(b);
          a.ms = an.ms; a.hz = an.hz; a.canales = an.canales; a.valido = an.valido; a.motivo = an.motivo;
          guardar = !an.reintentar;
        } else {
          guardar = false;
        }
        // Sin memoria (suena otro audio) o sin poder abrirlo: no es un fallo
        // del archivo. No se guarda y se analiza en la siguiente lista.
        if (!guardar) a.motivo = "Sin analizar todavía: actualiza la lista cuando no suene ningún audio";
        cambios = true;
      }
      if (guardar) {
        JsonObject o = nueva[a.id].to<JsonObject>();
        o["b"] = a.bytes; o["ms"] = a.ms; o["hz"] = a.hz; o["ch"] = a.canales; o["ok"] = a.valido;
        if (!a.motivo.empty()) o["m"] = a.motivo;
      }
      v.push_back(a);
    }
  };
  mirar(LittleFS, "/a");
  if (sd_) mirar(SD, "/mp3");
  if (cambios || c.size() != nueva.size()) {
    std::string out;
    serializeJson(nueva, out);
    cache.escribir("audios.json", out);
  }
  return v;
}

bool MediosFs::borrar(const std::string& id, std::string& error) {
  if (!idLocalValido(id) || !LittleFS.remove(("/a/" + id + ".mp3").c_str())) {
    error = sd_ ? "Los audios de la microSD se borran desde el ordenador" : "Audio no encontrado";
    return false;
  }
  return true;
}

bool MediosFs::empezar(const std::string& id) {
  abortar();
  id_subida_ = id;
  fallo_subida_ = false;
  subida_ = LittleFS.open(("/a/" + id + ".tmp").c_str(), "w");
  return (bool)subida_;
}

bool MediosFs::escribir(const uint8_t* d, size_t n) {
  if (!subida_ || fallo_subida_) return false;
  if (subida_.write(d, n) != n) fallo_subida_ = true;
  return !fallo_subida_;
}

bool MediosFs::terminar(Almacen& cache, AudioInfo& info) {
  if (!subida_) return false;
  subida_.close();
  std::string tmp = "/a/" + id_subida_ + ".tmp", fin = "/a/" + id_subida_ + ".mp3";
  info = AudioInfo();
  info.id = id_subida_;
  if (fallo_subida_) { LittleFS.remove(tmp.c_str()); info.motivo = "No queda espacio en la placa"; return false; }
  Analisis a;
  {
    ArchivoFs b(LittleFS.open(tmp.c_str(), "r"));  // se cierra antes de renombrar
    a = analizar(b);
  }
  info.bytes = a.bytes; info.ms = a.ms; info.hz = a.hz; info.canales = a.canales; info.valido = a.valido; info.motivo = a.motivo;
  if (!a.valido) { LittleFS.remove(tmp.c_str()); return false; }
  if (!LittleFS.rename(tmp.c_str(), fin.c_str())) { LittleFS.remove(tmp.c_str()); info.motivo = "No se pudo guardar"; return false; }
  listar(cache);  // actualiza la caché de duraciones
  return true;
}

void MediosFs::abortar() {
  if (subida_) {
    subida_.close();
    LittleFS.remove(("/a/" + id_subida_ + ".tmp").c_str());
  }
}

}  // namespace td
