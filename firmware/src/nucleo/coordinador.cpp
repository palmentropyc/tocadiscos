#include "coordinador.h"

namespace td {

Coordinador::Coordinador(Ejecutor& ejecutor, FuenteLocal& local, Avisador& avisos, Reloj& reloj)
    : ejecutor_(ejecutor), local_(local), avisos_(avisos), reloj_(reloj) {}

static bool localVivo(EstadoLocal e) {
  return e == EstadoLocal::Conectando || e == EstadoLocal::Sonando || e == EstadoLocal::Pausado;
}

uint32_t Coordinador::intencion(const Tarjeta& t, Origen o, Modo m) {
  terminar(Res::Cancelada);
  uint32_t gen = ++intencion_;
  peticion_ = gen;
  origen_ = o;
  hay_fin_ = false;
  fin_pasado_ = false;
  lista_ = t.lista();
  pasos_.clear();
  esperando_local_ = false;
  if (o != Origen::Tarjeta) activa_ = false;
  clave_ = t.clave();
  if (!t.local()) {
    bool desde_local = localVivo(local_.estado());
    if (desde_local) pasos_.push_back({Tipo::LocalParar, t});
    pasos_.push_back({Tipo::Spotify, t, m, desde_local ? 4 : 0});
  } else {
    EstadoLocal e = local_.estado();
    bool misma = local_.id() == t.id && localVivo(e);
    if (misma && e == EstadoLocal::Pausado && m != Modo::Pausar) pasos_.push_back({Tipo::LocalReanudar, t});
    else if (misma && m == Modo::Alternar) pasos_.push_back({Tipo::LocalPausar, t});
    else if (misma) pasos_.push_back({Tipo::LocalReanudar, t});  // ya conectando o sonando
    else {
      Paso liberar{Tipo::Spotify, t, Modo::Liberar};
      liberar.ultima = true;
      pasos_.push_back(liberar);
      pasos_.push_back({Tipo::LocalIniciar, t});
    }
  }
  avanzar();
  return gen;
}

void Coordinador::tarjeta(const std::string& uid) {
  uid_ = uid;
  const Tarjeta* t = col_.porUid(uid);
  if (!t) { avisos_.aviso(Evento::Desconocida); return; }
  bool misma = tarjetaEnCurso() && clave_ == t->clave();
  // Modo bloqueo: otra tarjeta no cambia la canción hasta que acabe o un
  // adulto la pare desde la web o el botón.
  if (!misma && col_.al_retirar == "bloqueo" && tarjetaEnCurso() && !fin_pasado_) { avisos_.aviso(Evento::Bloqueada); return; }
  retirada_ = false;
  if (misma || (activa_ && cambio_.pista() == t->clave())) return;  // una tarjeta mantenida o repuesta no repite
  seleccion_ = *t;
  hay_seleccion_ = true;
  avisos_.aviso(Evento::Aceptada);
  intencion(*t, Origen::Tarjeta, Modo::Reanudar);
}

void Coordinador::retirada() {
  uid_.clear();
  if (!retirada_) { retirada_ = true; retirada_ms_ = reloj_.ms(); }
}

uint32_t Coordinador::alternar(const Tarjeta& t, Origen o) {
  seleccion_ = t;
  hay_seleccion_ = true;
  return intencion(t, o, Modo::Alternar);
}

const Tarjeta* Coordinador::alAzar() {
  std::vector<const Tarjeta*> v;
  for (auto& t : col_.cards) if (!t.local()) v.push_back(&t);
  if (v.empty()) return nullptr;
  semilla_ = semilla_ * 1103515245u + 12345u + reloj_.ms();
  return v[(semilla_ >> 8) % v.size()];
}

uint32_t Coordinador::boton() {
  if (col_.boton == "nada") return 0;
  bool local = fuente_ == Fuente::Local && localVivo(local_.estado());
  const Tarjeta* r = col_.boton == "alternar" || local ? nullptr : alAzar();
  if (r) return intencion(*r, Origen::Boton, col_.boton == "azar" ? Modo::Azar : Modo::Seguir);
  if (!hay_seleccion_) {
    if (col_.cards.empty()) return 0;
    seleccion_ = col_.cards[0];
    hay_seleccion_ = true;
  }
  return alternar(seleccion_, Origen::Boton);
}

void Coordinador::pausarActual() {
  terminar(Res::Cancelada);
  peticion_ = ++intencion_;
  origen_ = Origen::Sistema;
  hay_fin_ = false;
  pasos_.clear();
  esperando_local_ = false;
  activa_ = false;
  if (fuente_ == Fuente::Local || localVivo(local_.estado())) pasos_.push_back({Tipo::LocalPausar, {}});
  if (fuente_ == Fuente::Spotify || en_curso_) {
    Paso p{Tipo::Spotify, {}, Modo::Pausar};
    p.ultima = true;
    pasos_.push_back(p);
  }
  avanzar();
}

void Coordinador::terminar(Res r, const std::string& motivo) {
  if (!peticion_) return;
  hechos_.push_back({peticion_, {r, motivo}});
  while (hechos_.size() > 8) hechos_.pop_front();
  peticion_ = 0;
}

bool Coordinador::resultado(uint32_t id, Resultado& r) const {
  for (auto& h : hechos_) if (h.id == id) { r = h.r; return true; }
  return false;
}

void Coordinador::avanzar() {
  while (!en_curso_ && !esperando_local_ && !pasos_.empty()) {
    Paso p = pasos_.front();
    pasos_.pop_front();
    switch (p.tipo) {
      case Tipo::LocalParar:
        local_.parar();
        if (fuente_ == Fuente::Local) fuente_ = Fuente::Ninguna;
        break;
      case Tipo::LocalPausar:
        local_.pausar();
        pausa_ms_ = reloj_.ms();
        if (pasos_.empty()) terminar(Res::Pausado);
        break;
      case Tipo::LocalReanudar:
        local_.reanudar();
        fuente_ = Fuente::Local;
        if (local_.estado() == EstadoLocal::Sonando) {
          if (origen_ == Origen::Tarjeta) { activa_ = true; cambio_.confirmada(p.t.clave(), reloj_.ms()); }
          terminar(Res::Sonando);
        } else {
          actual_ = p;
          esperando_local_ = true;
        }
        break;
      case Tipo::LocalIniciar:
        if (!local_.iniciar(p.t.id, col_.ganancia)) {
          avisos_.aviso(Evento::Error);
          terminar(Res::Error, local_.motivo());
          local_.parar();
          pasos_.clear();
          break;
        }
        fuente_ = Fuente::Local;
        actual_ = p;
        esperando_local_ = true;
        break;
      case Tipo::Spotify: {
        Orden o;
        o.gen = intencion_.load();
        o.uri = p.ultima ? uri_propia_ : p.t.uri();
        o.destino = col_.echo;
        o.modo = p.modo;
        o.esperas = p.esperas;
        if (p.ultima && o.uri.empty() && p.modo == Modo::Pausar) {  // nada propio que pausar
          if (pasos_.empty()) terminar(Res::Nada);
          break;
        }
        actual_ = p;
        en_curso_ = true;
        ejecutor_.encargar(o);
        break;
      }
    }
  }
}

void Coordinador::alResultado(uint32_t gen, const Resultado& r) {
  en_curso_ = false;
  bool viejo = gen != intencion_.load();
  if (r.r == Res::Sonando && !actual_.ultima) uri_propia_ = r.uri.empty() ? actual_.t.uri() : r.uri;
  if (viejo) {
    // Intención sustituida: no confirmar nada. Si llegó a sonar, la
    // intención nueva empieza pausando o sustituyendo la pista propia.
    if (r.r == Res::Sonando) {
      fuente_ = Fuente::Spotify;
      bool hay_pausa = false;
      for (auto& p : pasos_) hay_pausa = hay_pausa || (p.tipo == Tipo::Spotify);
      if (!hay_pausa && !esperando_local_) {
        Paso p{Tipo::Spotify, {}, Modo::Pausar};
        p.ultima = true;
        pasos_.push_front(p);
      }
    }
    avanzar();
    return;
  }
  switch (r.r) {
    case Res::Sonando:
      fuente_ = Fuente::Spotify;
      if (origen_ == Origen::Tarjeta) { activa_ = true; cambio_.confirmada(actual_.t.clave(), reloj_.ms()); }
      hay_fin_ = true;
      fin_ms_ = reloj_.ms() + (r.restante_ms >= 0 ? (uint32_t)r.restante_ms + FIN_MARGEN_MS : FIN_DESCONOCIDO_MS);
      terminar(Res::Sonando);
      break;
    case Res::Pausado:
      activa_ = false;
      if (pasos_.empty()) terminar(Res::Pausado);
      break;
    case Res::Nada:
      if (pasos_.empty()) terminar(Res::Nada);
      break;
    case Res::Bloqueada:
      avisos_.aviso(Evento::Bloqueada);
      pasos_.clear();
      if (origen_ == Origen::Tarjeta) activa_ = false;
      terminar(Res::Bloqueada, r.motivo);
      break;
    case Res::Cancelada:
      break;
    default:
      avisos_.aviso(Evento::Error);
      pasos_.clear();
      activa_ = false;
      terminar(r.r, r.motivo);
      break;
  }
  avanzar();
}

void Coordinador::vigilarLocal() {
  EstadoLocal e = local_.estado();
  if (esperando_local_) {
    if (e == EstadoLocal::Sonando) {
      esperando_local_ = false;
      if (origen_ == Origen::Tarjeta) { activa_ = true; cambio_.confirmada(actual_.t.clave(), reloj_.ms()); }
      terminar(Res::Sonando);
    } else if (e == EstadoLocal::Pausado) {
      esperando_local_ = false;  // pausado mientras conectaba
      terminar(Res::Pausado);
    } else if (!localVivo(e)) {
      esperando_local_ = false;
    }
  }
  if (e == EstadoLocal::Terminado) {
    local_.parar();  // libera el Bluetooth
    fuente_ = Fuente::Ninguna;
    activa_ = false;
  } else if (e == EstadoLocal::Error) {
    avisos_.aviso(Evento::Error);
    terminar(Res::Error, local_.motivo());
    local_.parar();
    fuente_ = Fuente::Ninguna;
    activa_ = false;
  } else if (e == EstadoLocal::Pausado && !esperando_local_ && pasos_.empty() &&
             diferencia(reloj_.ms(), pausa_ms_) >= (int32_t)PAUSA_LARGA_MS) {
    local_.parar();  // pausa larga: soltar el altavoz
    fuente_ = Fuente::Ninguna;
  }
}

void Coordinador::paso() {
  uint32_t gen;
  Resultado r;
  while (ejecutor_.recoger(gen, r)) alResultado(gen, r);
  vigilarLocal();
  if (hay_fin_ && fuente_ == Fuente::Spotify && diferencia(reloj_.ms(), fin_ms_) >= 0) {
    hay_fin_ = false;  // la pista de Spotify ha terminado
    fin_pasado_ = true;
    if (!lista_) activa_ = false;  // una lista sigue con la canción siguiente
  }
  if (retirada_ && diferencia(reloj_.ms(), retirada_ms_) >= (int32_t)RETIRADA_MS) {
    retirada_ = false;
    // En los modos «entera» y «bloqueo» la canción sigue hasta el final.
    if (col_.al_retirar == "pausa" && tarjetaEnCurso()) pausarActual();
  }
  avanzar();
}

}  // namespace td
