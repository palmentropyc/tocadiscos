# Mando musical por wifi · firmware MicroPython

> Referencia recuperable. Desde el 17 de diciembre de 2026 la placa usa el [firmware C++](../firmware/README.md), que mantiene los mismos archivos de configuración. Para volver a esta versión, sigue [Volver a MicroPython](../firmware/README.md#volver-a-micropython). Los comandos de abajo se ejecutan desde esta carpeta.

ESP32-D0WD-V3 con MicroPython 1.29. La placa usa directamente Spotify Connect por HTTPS. El Echo reproduce la música. No hay streaming de audio a través de la placa.

- BOOT, pulsar y soltar una vez para reproducir [Doble Vida](https://open.spotify.com/track/2ARuQCjfOMW878sfb6yYty) en el Echo Dot Salón. Pulsar de nuevo para pausar. Si la misma canción está en pausa se usa su posición. Durante las peticiones de red las pulsaciones adicionales se ignoran.
- EN reinicia el microcontrolador. No detiene una canción que ya suene en el Echo. Evitar mantener BOOT pulsado al reiniciar porque activa el modo de programación.
- Si hay una reproducción distinta en curso, la respeta. Si el destino no está disponible, falla sin usar otro altavoz. No hay lector NFC conectado ni control de la cola posterior de Spotify.

## Archivos y mantenimiento

En el Mac, un entorno Python con mpremote y los archivos de esta carpeta. Ajustar el puerto si cambia. La carga por USB interrumpe el programa. Reiniciar al terminar.

```sh
P=/dev/cu.usbserial-0001
mpremote connect "$P" fs cp main.py radio.py roots.pem avisos.py biblioteca.py lector.py localweb.py index.html :
python provision.py "$P" wifi "$SSID"
python provision.py "$P" spotify "$CLIENT_ID"
mpremote connect "$P" reset
```

La provisión usa el llavero del Mac para wifi y el navegador con PKCE para Spotify. La aplicación personal requiere la redirección http://127.0.0.1:8989/login. Mantener el acceso físico a la placa bajo control. wifi.json y auth.json se guardan en la flash sin cifrado. Al retirar la placa, revocar el permiso de la aplicación en Spotify y borrar la flash. Repetir la provisión de Spotify si caduca el permiso o se revoca.

roots.pem contiene certificados públicos raíz extraídos del sistema del Mac. Revisar la cadena TLS si Spotify cambia de autoridad. El reloj se sincroniza por NTP al arrancar. La prueba local con mpremote run test_local.py simula respuestas de Spotify y no envía música. Reiniciar al terminar.

## Resultado en placa · 16 de diciembre de 2026

Wifi de 2,4 GHz, sincronización de reloj, OAuth y API por HTTPS ejecutados en la placa. Spotify confirmó Doble Vida en Echo Dot Salón a 1.554 ms y la pausa a 9.812 ms. Pasaron 4,4 s desde la primera orden hasta confirmar la reproducción, incluido el tiempo de consulta. Tras reiniciar la placa por EN se simularon dos pulsaciones en GPIO0 por DTR desde el Mac. El firmware reanudó la pista (confirmación a 11.464 ms) y la pausó (15.774 ms). El Mac alimentó la placa y activó las entradas, sin intermediar las llamadas a Spotify. Pendientes la pulsación manual, el arranque en frío con cargador independiente y la prueba tras una noche de inactividad. No se verificó acústicamente.

## Montaje con sonido · 16 de diciembre

[Plantilla a tamaño real](../montaje.svg). Interior orientativo de 160 × 110 × 60 mm. Comprobar holgura del USB, pines y lector real antes de pegar. Probar primero la tarjeta sobre la tapa, con cinta provisional. Una tapa de cartón liso o plástico de 1–3 mm es un buen punto de partida. Sin metal, imanes ni cinta metalizada en la zona de lectura. Cartón solo para pruebas supervisadas. Para uso habitual, tapa asegurada, cables fuera del alcance, sujeción del USB y ventilación.

Desconectar el USB. ESP32 al lado de la protoboard sobre soportes aislantes. No tapar los pines ni la antena. Llevar 3V3 y GND a los dos carriles laterales de un mismo lado. Usar el mismo tramo de carril y verificar la continuidad antes de alimentar. Cables hembra-macho de cada módulo a los carriles y hembra-hembra entre pines de las placas.

| Módulo | Señal → ESP32 |
|---|---|
| DAOKAI B0B5D6NDM2 activo bajo | VCC → 3V3, GND → GND, I/O → D25 |
| Hailege B0CJY2GQZ8, propuesta SPI pendiente de comprobar en el módulo | Alimentación según etiquetas a 3,3 V, GND común, SCK → D18, MISO → D19, MOSI → D23, SS/CS → D27 |

Comprobar el selector de modo y el pinout del lector antes de conectar, sin guiarse por el orden físico ni usar el esquema UART del lector rojo. No conectar el buzzer SFM-27 de dos cables directamente a D25. El perfil instalado usa señal activa baja para el DAOKAI. Para utilizar el SFM-27 con un transistor NPN y las resistencias correspondientes hay que cambiar ACTIVO a 1 antes de cablear. No montar ambos a la vez.

En BOOT, un pulso de 40 ms al solicitar reproducción, pausa silenciosa, dos pulsos ante otra reproducción activa y uno de 130 ms ante error. Límite de un aviso cada 1,2 s. El módulo avisos.Cambio queda preparado para que el futuro lector invoque presente al detectar una tarjeta, retirada al vaciarse y confirmada al iniciar una pista. Exige 2 s sin tarjeta y 10 s desde el inicio para cambiar de pista. Tarjeta desconocida, tres pulsos. El sondeo y el aprendizaje ya están integrados en main.py. La comprobación de estos eventos con el lector físico sigue pendiente. Los pitidos breves limitan la duración, no el volumen. Probar lejos del niño.

## Web local · opción A

Abrir http://tocadiscos.local/ desde la misma LAN. También puedes usar la IP que el router asigne a la placa. Usar siempre el mismo nombre para conservar las imágenes y el acceso de ese navegador. HTTP sin cifrar, solo para una red de confianza. No exponer fuera de casa.

1. Pulsar Vincular navegador y mantener BOOT tres segundos dentro del minuto siguiente. Solo aprobar una petición que acabes de iniciar. El dispositivo guarda las huellas de los seis últimos navegadores en vinculos.json. Ajustes permite revocarlos todos.
2. En Colección añadir el enlace de una canción, título y artista o capturar la pista actual desde Spotify. Si no hay sesión de reproducción, pegar el enlace. Las canciones se guardan aunque no tengan UID. Máximo 60 fichas y 18 kB de configuración. No cerrar la caja dejando BOOT inaccesible sin vincular antes el teléfono.
3. Editar y elegir una imagen horizontal de proporción 81:50. El navegador la recorta por el centro a 972 × 600 y conserva una imagen por canción en IndexedDB. Solo se suben a la placa títulos, artistas, identificadores y altavoz. Para trasladar las imágenes, exportar la copia JSON desde el navegador que las tiene e importarla en el otro. La importación sustituye la colección de la placa. Imprimir ofrece A4 con 10 pegatinas de 81 × 50 mm por hoja. No incluye una línea de corte vectorial para imprenta.
4. PN532 SPI opcional. Arrancar con el lector conectado y configurado en SPI. En Editar pulsar Leer tarjeta antes de depositarla. Retirarla, guardar y probar de nuevo. El campo manual acepta 4, 7 o 10 bytes en hexadecimal. No escribir en las tarjetas. El montaje físico y la detección bajo la tapa están pendientes de prueba.
5. Cada petición a Spotify bloquea unos segundos la lectura de botones y tarjetas. Una pulsación breve en BOOT controla la última pista seleccionada o la primera al reiniciar. La web y la reproducción local no requieren el Mac, pero Spotify necesita Internet. El control de volumen y los pulsadores externos no forman parte de esta versión.

Actualizar la aplicación sin sobrescribir las claves ni la colección desde esta carpeta con el entorno de mpremote activado.

```sh
P=/dev/cu.usbserial-0001
mpremote connect "$P" fs cp biblioteca.py localweb.py lector.py index.html avisos.py radio.py main.py :
mpremote connect "$P" reset
```
