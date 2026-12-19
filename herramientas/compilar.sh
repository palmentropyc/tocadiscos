#!/usr/bin/env bash
# Compilación reproducible: dependencias fijadas y parcheadas, pruebas en el
# ordenador y las tres imágenes PlatformIO (firmware, voz y MP3) con tamaños.
#   herramientas/compilar.sh            todo
#   herramientas/compilar.sh pruebas    solo pruebas sin placa
#   herramientas/compilar.sh firmware   solo prepara y compila el firmware (para instalarlo)
#   PIO=/ruta/a/pio herramientas/compilar.sh
# ESP-IDF 4.4 requiere Python ≤ 3.12 para PlatformIO (p. ej. /usr/bin/python3).
set -euo pipefail
RAIZ="$(cd "$(dirname "$0")/.." && pwd)"
PIO="${PIO:-$HOME/.local/venvs/esp39/bin/pio}"  # PlatformIO instalado con Python ≤ 3.12
A2DP_URL=https://github.com/pschatzmann/ESP32-A2DP.git
A2DP_COMMIT=83ea80a3c8ea35d3da5707774ed9dc9fa5497482

preparar() {  # $1 carpeta del proyecto, $2 parche
  local lib="$1/lib/ESP32-A2DP"
  if [ ! -d "$lib/.git" ]; then
    git clone -q "$A2DP_URL" "$lib"
  fi
  git -C "$lib" checkout -q -f "$A2DP_COMMIT"
  git -C "$lib" clean -qfd
  git -C "$lib" apply "$2"
}

if [ "${1:-}" != firmware ]; then
  echo "== Pruebas sin placa (firmware/test)"
  (cd "$RAIZ/firmware" && "$PIO" test -e native)
fi
[ "${1:-}" = pruebas ] && exit 0

preparar "$RAIZ/firmware" "$RAIZ/firmware/a2dp.patch"
python3 "$RAIZ/herramientas/sdkconfig.py"
# La configuración generada tiene prioridad sobre sdkconfig.defaults: regenerarla si cambió
if [ "$RAIZ/firmware/sdkconfig.defaults" -nt "$RAIZ/firmware/sdkconfig.esp32" ]; then
  rm -f "$RAIZ/firmware/sdkconfig.esp32"
fi
proyectos=(firmware)
if [ "${1:-}" != firmware ]; then
  preparar "$RAIZ/pruebas/voz" "$RAIZ/pruebas/voz/scan.patch"
  preparar "$RAIZ/pruebas/mp3" "$RAIZ/pruebas/mp3/scan.patch"
  proyectos+=(pruebas/voz pruebas/mp3)
fi

resumen=()
for p in "${proyectos[@]}"; do
  echo "== Compilando $p"
  env=$([ "$p" = firmware ] && echo esp32 || echo esp32dev)
  if salida=$(cd "$RAIZ/$p" && "$PIO" run -e "$env" 2>&1); then
    linea=$(printf '%s\n' "$salida" | grep -E '^(RAM|Flash):' | tr -s ' ' | tr '\n' ' ')
    resumen+=("$p · $linea")
  else
    printf '%s\n' "$salida" | grep -E 'error|Error' | head -20
    resumen+=("$p · ERROR")
  fi
done
if [ -f "$RAIZ/firmware/sdkconfig.esp32" ]; then
  if python3 "$RAIZ/herramientas/sdkconfig.py" --comprobar "$RAIZ/firmware/sdkconfig.esp32"; then
    resumen+=("sdkconfig · cambios de memoria aplicados")
  else
    resumen+=("sdkconfig · ERROR: Kconfig descartó cambios")
  fi
fi
echo
echo "== Resumen"
printf '%s\n' "${resumen[@]}"
elf="$RAIZ/firmware/.pio/build/esp32/firmware.elf"
if [ -f "$elf" ]; then
  echo "Imagen del firmware: $(stat -f%z "$RAIZ/firmware/.pio/build/esp32/firmware.bin" 2>/dev/null || stat -c%s "$RAIZ/firmware/.pio/build/esp32/firmware.bin") bytes de 2097152 (app0)"
fi
