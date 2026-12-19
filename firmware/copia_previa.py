# Antes de cada «pio run -t upload»: copia la configuración de la placa
# (fichas, lugares, vínculos, wifi y cuentas) a ../tocadiscos-privado/copias.
# Subir el firmware no borra LittleFS, pero así un borrado accidental de la
# flash no pierde nada. Si la copia falla, no se instala. Para instalar sin
# copia (placa nueva o sin firmware C++): TOCADISCOS_SIN_COPIA=1.
Import("env")
import os, subprocess

HERRAMIENTA = os.path.join(env.subst("$PROJECT_DIR"), "..", "herramientas", "tocadiscos.py")


def respaldo(source, target, env):
    if os.environ.get("TOCADISCOS_SIN_COPIA"):
        print("Instalación sin copia previa (TOCADISCOS_SIN_COPIA)")
        return
    puerto = env.subst("$UPLOAD_PORT") or os.environ.get("TOCADISCOS_PUERTO", "/dev/cu.usbserial-0001")
    print("Copia de la configuración antes de instalar…")
    if subprocess.run([env.subst("$PYTHONEXE"), HERRAMIENTA, "--puerto", puerto, "respaldo"]).returncode:
        print("No se pudo copiar la configuración. Para instalar igualmente: TOCADISCOS_SIN_COPIA=1")
        env.Exit(1)


env.AddPreAction("upload", respaldo)
