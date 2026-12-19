#!/usr/bin/env python3
"""Mantenimiento del firmware C++ por USB, sin red.

Abre el puerto con DTR y RTS desactivados: en esta placa DTR está cableado a
GPIO0 (BOOT) y una pulsación breve de BOOT alterna la música.

  python herramientas/tocadiscos.py info
  python herramientas/tocadiscos.py ls
  python herramientas/tocadiscos.py put cards.json            # también lugares.json, auth-<lugar>.json, bt-<lugar>.json…
  python herramientas/tocadiscos.py get cards.json [salida]  # wifi.json y auth*.json solo con --secreto
  python herramientas/tocadiscos.py put nombre.txt           # nombre Bluetooth de la placa (por defecto «Tocadiscos»)
  python herramientas/tocadiscos.py audio cuento.mp3 [id]    # a /a/<id>.mp3, validado en la placa al listar
  python herramientas/tocadiscos.py migrar <carpeta>         # JSON copiados de MicroPython
  python herramientas/tocadiscos.py wifi <SSID>              # añade la red; clave del llavero del Mac o por teclado
  python herramientas/tocadiscos.py spotify <CLIENT_ID>      # PKCE en el navegador, para el lugar actual
  python herramientas/tocadiscos.py copia <archivo.bin>      # lee la flash dos veces y compara
  python herramientas/tocadiscos.py respaldo [carpeta]       # todos los JSON, a ../tocadiscos-privado/copias/<fecha>
  python herramientas/tocadiscos.py vincular                 # aprueba el navegador que pulsó Vincular (como BOOT)
  python herramientas/tocadiscos.py tls                      # memoria durante una consulta a Spotify, sin reproducir
  python herramientas/tocadiscos.py diagnostico              # prueba guiada del cableado: lector, microSD, zumbador, botón
  python herramientas/tocadiscos.py reiniciar

Puerto: --puerto o TOCADISCOS_PUERTO (por defecto /dev/cu.usbserial-0001).
"""
import argparse, hashlib, json, os, pathlib, re, subprocess, sys, time

import serial

RAIZ = pathlib.Path(__file__).resolve().parent.parent
CONFIG = ('wifi.json', 'auth.json', 'cards.json', 'vinculos.json', 'bt.json', 'lugares.json', 'audios.json', 'nombre.txt')
COPIAS = RAIZ.parent / 'tocadiscos-privado' / 'copias'  # fuera de Git: llevan claves


def permitido(nombre):
    # Además de CONFIG, los archivos de cada lugar: auth-casa.json, bt-l2.json
    return nombre in CONFIG or re.fullmatch(r'(auth|bt)-[a-z0-9]{1,8}\.json', nombre) is not None


def secreto(nombre):
    return nombre == 'wifi.json' or nombre.startswith('auth')


class Placa:
    def __init__(self, puerto):
        s = serial.Serial()
        s.port = puerto
        s.baudrate = 115200
        s.timeout = 1
        s.dtr = False
        s.rts = False
        s.open()
        self.s = s
        time.sleep(0.1)
        s.reset_input_buffer()
        # Abrir el puerto reinicia la placa, que no atiende la consola hasta
        # acabar el arranque (búsqueda de wifi incluida, unos 16 s).
        fin = time.time() + 40
        while time.time() < fin:
            s.write(b'\nTD INFO\n')
            t = time.time() + 2
            while time.time() < t:
                if s.readline().startswith(b'TD INFO'):
                    # descarta las respuestas a los INFO anteriores
                    s.timeout = 0.5
                    while s.readline():
                        pass
                    s.timeout = 1
                    return
        raise SystemExit('La placa no responde. ¿Firmware C++ instalado y puerto libre?')

    def orden(self, texto, espera=10, binario=None):
        self.s.write(b'\nTD ' + texto.encode() + b'\n')
        fin = time.time() + espera
        while time.time() < fin:
            linea = self.s.readline().decode('utf-8', 'replace').strip()
            if not linea.startswith('TD '):
                continue
            if linea == 'TD READY' and binario is not None:
                for i in range(0, len(binario), 2048):
                    self.s.write(binario[i:i + 2048])
                    self.s.flush()
                fin = time.time() + espera + len(binario) / 8000
                continue
            if linea.startswith('TD ERR'):
                raise SystemExit('Placa: ' + linea[7:])
            return linea[3:]
        raise SystemExit('La placa no responde. ¿Firmware C++ instalado y puerto libre?')

    def put(self, nombre, datos):
        r = self.orden('PUT %s %d' % (nombre, len(datos)), binario=datos)
        if nombre.endswith('.json') and r != 'OK ' + hashlib.sha256(datos).hexdigest():
            raise SystemExit('Verificación fallida: ' + r)
        return r

    def get(self, nombre):
        r = self.orden('GET ' + nombre)
        if not r.startswith('DATA '):
            raise SystemExit(r)
        return bytes.fromhex(r[5:])


def diagnostico(placa):
    """Prueba guiada del cableado. Mientras dura, tarjetas y botón no reproducen nada."""
    def estado():
        return json.loads(placa.orden('DIAG')[5:])

    def si(pregunta):
        try:
            return input(pregunta + ' [S/n] ').strip().lower() in ('', 's', 'si', 'sí', 'y')
        except EOFError:
            return False

    fallos = []

    def resultado(ok, bien, mal):
        print('   ✓ ' + bien if ok else '   ✗ ' + mal)
        if not ok:
            fallos.append(mal)

    try:
        d = estado()
        print('\n1. Lector NFC (SCK→D18, MISO→D19, MOSI→D23, NSS→D27, 3V3→raíl +, GND→raíl −)')
        resultado(d['nfc'], 'Responde (firmware del PN532 %s).' % d['nfc_version'],
                  'El lector NFC no responde: revisa sus 6 cables (y los 2 de alimentación de la placa a los raíles) y que los interruptores estén en SET0=L, SET1=H (modo SPI).')

        print('\n2. microSD (CS→D26, SCK→D14, MOSI→D13, MISO→D32, VCC→VIN de 5 V, GND→raíl −)')
        resultado(d['sd'], 'Tarjeta %s de %s MB.' % (d.get('sd_tipo'), d.get('sd_mb')),
                  'No se detecta la microSD: ¿está metida la tarjeta y formateada en FAT32? Revisa sus 6 cables; VCC va al pin de 5 V '
                  '(VIN, «VN» junto al USB), no a 3V3. Si no usas microSD, ignora esto.')

        print('\n3. Zumbador (I/O→D25, VCC→raíl +, GND→raíl −)')
        for hz in (523, 659, 784):
            placa.orden('BEEP %d' % hz)
        resultado(si('   ¿Has oído tres notas subiendo?'), 'Suena.',
                  'El zumbador no suena: revisa sus 3 cables. Si no lo has montado, ignora esto.')

        print('\n4. Botón (una pata→D33, la otra→GND). Púlsalo varias veces en los próximos 10 s; también vale BOOT.')
        pulsaciones, antes, fin = 0, False, time.time() + 10
        while time.time() < fin:
            d = estado()
            ahora = d['boton'] or d['boot']
            if ahora and not antes:
                pulsaciones += 1
            antes = ahora
            print('\r   %-8s pulsaciones: %d   quedan %2d s ' % ('PULSADO' if ahora else 'suelto', pulsaciones, fin - time.time()),
                  end='', flush=True)
            time.sleep(0.1)
        print()
        resultado(pulsaciones > 0, '%d pulsaciones. Si contó más de las que hiciste, algún cable hace falso contacto.' % pulsaciones,
                  'No se ha detectado ninguna pulsación: revisa los 2 cables del botón. Si no lo has montado, ignora esto.')

        print('\n5. Tarjeta: acerca una al lector (15 s). No sonará nada.')
        uid, fin = '', time.time() + 15
        while time.time() < fin and not uid:
            uid = estado()['tarjeta']
            time.sleep(0.2)
        resultado(bool(uid), 'Leída: %s.' % uid, 'No se ha leído ninguna tarjeta: acércala al centro del lector, sin metal cerca.')

        if si('\n6. Prueba de falsos contactos: 20 s moviendo los cables uno a uno con el dedo. ¿Empezamos?'):
            base, caidas, antes, fin = estado()['nfc_fallos'], 0, True, time.time() + 20
            while time.time() < fin:
                d = estado()
                if antes and not d['nfc']:
                    caidas += 1
                antes = d['nfc']
                print('\r   lector %-11s errores de lectura: %-4d botón %-8s quedan %2d s ' % (
                    'OK' if d['nfc'] else 'CAÍDO', d['nfc_fallos'] - base, 'PULSADO' if d['boton'] else 'suelto',
                    fin - time.time()), end='', flush=True)
                time.sleep(0.2)
            print()
            resultado(not caidas, 'El lector no se ha caído.',
                      'El lector se ha caído %d veces: el cable que movías en ese momento hace mal contacto.' % caidas)
    finally:
        placa.orden('DIAG FIN')

    print('\nTodo correcto.' if not fallos else '\nRevisa:\n- ' + '\n- '.join(fallos))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--puerto', default=os.environ.get('TOCADISCOS_PUERTO', '/dev/cu.usbserial-0001'))
    ap.add_argument('--secreto', action='store_true', help='permitir leer wifi.json o auth.json')
    ap.add_argument('orden')
    ap.add_argument('args', nargs='*')
    a = ap.parse_args()

    if a.orden == 'copia':
        destino = pathlib.Path(a.args[0])
        copias = []
        for n in ('a', 'b'):
            p = destino.with_suffix('.%s.bin' % n)
            subprocess.run([sys.executable, '-m', 'esptool', '--port', a.puerto, '--baud', '115200',
                            'read-flash', '0', '0x400000', str(p)], check=True)
            copias.append(hashlib.sha256(p.read_bytes()).hexdigest())
        if copias[0] != copias[1]:
            raise SystemExit('Las dos lecturas no coinciden: repite la copia')
        destino.with_suffix('.a.bin').rename(destino)
        destino.with_suffix('.b.bin').unlink()
        os.chmod(destino, 0o600)
        print('Copia verificada', copias[0], destino, '(contiene credenciales: fuera de Git)')
        return

    placa = Placa(a.puerto)
    if a.orden == 'info':
        print(json.dumps(json.loads(placa.orden('INFO')[5:]), indent=1, ensure_ascii=False))
    elif a.orden == 'respaldo':
        # Copia de toda la configuración, claves incluidas, fuera del repo. La
        # usa la instalación (copia_previa.py) antes de cada subida.
        destino = pathlib.Path(a.args[0]) if a.args else COPIAS / time.strftime('%Y%m%d-%H%M%S')
        nombres = [x.split(':')[0].lstrip('/') for x in placa.orden('LS').split()[1:]]
        nombres = [n for n in nombres if '/' not in n and permitido(n)]
        if 'cards.json' not in nombres:
            raise SystemExit('La placa no tiene cards.json: no hay nada que copiar')
        destino.mkdir(parents=True, exist_ok=True)
        os.chmod(destino, 0o700)
        hechos = []
        for n in nombres:
            try:
                datos = placa.get(n)
            except SystemExit as e:  # firmware anterior sin permiso de lectura para ese archivo
                if n == 'cards.json':
                    raise
                print('Aviso: %s no se pudo leer (%s)' % (n, e))
                continue
            p = destino / n
            p.write_bytes(datos)
            os.chmod(p, 0o600)
            hechos.append(n)
        print('Copia de %s en %s' % (', '.join(hechos), destino))
        if not a.args:  # se guardan las 30 últimas
            for viejo in sorted(COPIAS.iterdir())[:-30]:
                for f in viejo.iterdir():
                    f.unlink()
                viejo.rmdir()
    elif a.orden == 'ls':
        print('\n'.join(placa.orden('LS').split()[1:]))
    elif a.orden == 'get':
        nombre = a.args[0]
        if secreto(nombre) and not a.secreto:
            raise SystemExit('Contiene credenciales. Repite con --secreto si es para una copia privada.')
        datos = placa.get(nombre)
        if len(a.args) > 1:
            pathlib.Path(a.args[1]).write_bytes(datos)
            os.chmod(a.args[1], 0o600)
        elif not secreto(nombre):
            print(datos.decode())
    elif a.orden == 'put':
        ruta = pathlib.Path(a.args[0])
        nombre = a.args[1] if len(a.args) > 1 else ruta.name
        if not permitido(nombre):
            raise SystemExit('Nombre no permitido: ' + ', '.join(CONFIG) + ', auth-<lugar>.json o bt-<lugar>.json')
        print(nombre, placa.put(nombre, ruta.read_bytes()).split()[0])
    elif a.orden == 'audio':
        ruta = pathlib.Path(a.args[0])
        ident = a.args[1] if len(a.args) > 1 else ruta.stem.lower()
        if not re.fullmatch(r'[a-z0-9_-]{1,32}', ident):
            raise SystemExit('Identificador: minúsculas, números, - o _ (hasta 32)')
        datos = ruta.read_bytes()
        print('Enviando %d bytes (unos %d s)…' % (len(datos), len(datos) // 11000))
        print(ident, placa.put('a/%s.mp3' % ident, datos))
    elif a.orden == 'migrar':
        carpeta = pathlib.Path(a.args[0])
        for nombre in ('wifi.json', 'auth.json', 'vinculos.json', 'cards.json', 'bt.json'):
            p = carpeta / nombre
            if p.exists():
                print(nombre, placa.put(nombre, p.read_bytes()).split()[0])
            else:
                print(nombre, 'no está, se omite')
    elif a.orden == 'wifi':
        ssid = a.args[0]
        clave = None
        if sys.platform == 'darwin':  # en un Mac, la clave guardada en el llavero
            r = subprocess.run(['security', 'find-generic-password', '-D', 'AirPort network password', '-a', ssid, '-w'],
                               capture_output=True)
            if r.returncode == 0:
                clave = r.stdout.decode().rstrip('\n')
        if clave is None:
            import getpass
            clave = getpass.getpass('Clave de la wifi «%s» (no se muestra): ' % ssid)
        # Se añade a las redes que ya hay (de todos los lugares). Una red nueva
        # pasa al lugar actual al arrancar.
        try:
            redes = json.loads(placa.get('wifi.json'))
        except SystemExit:
            redes = []
        if redes and isinstance(redes[0], str):  # formato anterior: [ssid, clave]
            redes = [redes]
        redes = [r for r in redes if r[0] != ssid] + [[ssid, clave]]
        print('wifi.json', placa.put('wifi.json', json.dumps(redes, ensure_ascii=False).encode()).split()[0])
    elif a.orden == 'spotify':
        sys.path.insert(0, str(RAIZ / 'micropython'))
        from prueba_echo import login
        datos = login(a.args[0], True, True)
        # La placa lo asigna al lugar actual al arrancar (auth-<lugar>.json)
        print('auth.json', placa.put('auth.json', json.dumps([a.args[0], datos['refresh_token']]).encode()).split()[0])
    elif a.orden == 'vincular':
        # Abrir el puerto reinicia la placa (y borra lo pendiente); Placa ya
        # esperó al arranque y se aprueba con el puerto abierto.
        print('Pulsa «Vincular navegador» en el móvil durante el próximo minuto.')
        fin = time.time() + 60
        while time.time() < fin:
            placa.s.write(b'\nTD PAIR\n')
            t = time.time() + 2
            while time.time() < t:
                linea = placa.s.readline().decode('utf-8', 'replace').strip()
                if linea.startswith('TD OK'):
                    print('Navegador vinculado. Recarga la página.')
                    return
        raise SystemExit('Nadie pidió vincular en el minuto. Repite la orden.')
    elif a.orden == 'tls':
        print(placa.orden('TLS', espera=40))
    elif a.orden == 'diagnostico':
        diagnostico(placa)
    elif a.orden == 'reiniciar':
        print(placa.orden('REBOOT'))
    else:
        raise SystemExit('Orden desconocida. Usa --help.')
    if a.orden in ('put', 'migrar', 'wifi', 'spotify'):
        # wifi, Spotify, Bluetooth y vínculos se leen al arrancar
        print('Reiniciando para aplicar la configuración:', placa.orden('REBOOT'))


if __name__ == '__main__':
    main()
