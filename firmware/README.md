# Firmware C++ del tocadiscos

Un solo firmware para el ESP32-D0WD-V3 de 4 MB, sin PSRAM. Controla Spotify Connect por HTTPS y envía MP3 guardados en la placa al Echo por Bluetooth A2DP. También sirve la web local y lee las tarjetas con el PN532. Sustituye al firmware MicroPython, que se conserva en [`../micropython`](../micropython/README.md) como referencia recuperable.

## Arquitectura

Se eligió portar a C++ con Arduino, compilado como componente de ESP-IDF 4.4.7, en lugar de añadir un módulo nativo a MicroPython. Tres motivos:

- MicroPython 1.29 no incluye Bluetooth clásico ni A2DP. Añadirlo exigía compilar un MicroPython propio con Bluedroid y mantener el puente con C.
- Los prototipos de `pruebas/` ya usaban ESP32-A2DP y minimp3 en C++.
- En la placa, el obstáculo era la memoria. Con el SDK precompilado de Arduino, wifi y Bluetooth clásico a la vez dejaban 19 kB libres, y una sesión TLS necesita entre 21 y 36 kB. Compilar ESP-IDF permite ajustar su configuración (ver [Memoria](#memoria)).

| Capa | Contenido |
|---|---|
| `src/nucleo/` | Lógica portátil, sin Arduino: colección v2 y migración, lugares, vinculación de navegadores, avisos y reglas de cambio, cliente de Spotify, analizador y decodificador MP3, enlace Bluetooth, sesión local, coordinador de fuentes, API web y protocolo PN532. Se compila igual en el ordenador para las pruebas. |
| `src/placa/` | Adaptadores del ESP32: LittleFS y microSD, wifi, mDNS, NTP y TLS, A2DP, servidor web y consola serie. |
| `test/` | 59 pruebas Unity con AddressSanitizer y UBSan, sobre dobles de reloj, almacenamiento, Spotify, Bluetooth, NFC y medios. |

En la placa hay cinco tareas. El bucle principal atiende el botón, el NFC, el coordinador, el zumbador y la consola. La tarea web sirve el puerto 80. La tarea de Spotify hace una petición TLS cada vez. Encima está la pila Bluetooth. Las tareas propias corren en el núcleo 1, porque en el 0 están wifi y Bluetooth. Con las tareas de Spotify y web en el núcleo 0, las respuestas TLS no llegaban. El coordinador numera cada intento: una respuesta tardía de Spotify no puede arrancar una pista ya retirada, y si llega cuando ya suena, se pausa.

## Particiones y espacio

| Partición | Desplazamiento | Tamaño | Uso |
|---|---|---|---|
| nvs | 0x9000 | 20 kB | Claves de vínculo Bluetooth (Bluedroid) y wifi |
| otadata | 0xE000 | 8 kB | Sin OTA; se mantiene por compatibilidad |
| app0 | 0x10000 | 2 MB | Firmware de 1.520.928 bytes (72,5 %) |
| spiffs | 0x210000 | 1,94 MB | LittleFS con la configuración y los MP3 en `/a/<id>.mp3` |

Con la configuración ocupando unos 16 kB, quedan 1,99 MB para audio. En minutos:

| Formato | Minutos |
|---|---|
| Voz mono a 24 kbps | 11 |
| Voz mono a 32 kbps | 8 |
| Mono a 48 kbps (los MP3 de `pruebas/mp3`) | 5,5 |
| Estéreo a 128 kbps | 2 |

Para cuentos cortos basta la flash. Para más audio sin SD, sirve una placa con ESP32 original y 16 MB de flash, por ejemplo la Freenove FNK0090Q, o placas con el módulo ESP32-WROVER-E N16R8 o ESP32-WROOM-32E N16. Quedarían unos 14 MB, cerca de una hora de voz a 32 kbps. Hacen falta otra tabla de particiones y activar la PSRAM. Los ESP32-S3, C3 y C6 no valen: no tienen Bluetooth clásico, y A2DP lo necesita. A partir de unos diez minutos de voz compensa la microSD opcional (#7). Si se necesitara más espacio sin SD, la aplicación cabe en 1,6 MB: reducir `app0` daría unos 400 kB más de LittleFS, 1,7 minutos a 32 kbps. Hacerlo obliga a borrar la flash y volver a migrar.

La microSD, si está, se monta en HSPI (SCK 14, MISO 32, MOSI 13, CS 26) y se busca `/mp3/<id>.mp3` cuando el audio no está en la flash. El PN532 sigue en VSPI (SCK 18, MISO 19, MOSI 23, CS 27) y el zumbador en D25. Sin tarjeta el firmware arranca igual (`SD 0` en el registro). El lector y una tarjeta FAT32 de 8 GB se han detectado en la placa; falta probar la reproducción desde ella.

## Memoria

El heap que informa `ESP.getFreeHeap()` incluye unos 28 kB de IRAM que solo admiten accesos de 32 bits. `/diag` separa `heap_8bit`, la memoria útil para cualquier dato, de `heap_32bit`. Medido en la placa el 17 de diciembre de 2026, con wifi conectado y web activa:

| Estado | Memoria de 8 bits libre |
|---|---|
| En reposo, Bluetooth iniciado | 65,5 kB |
| Reproduciendo un MP3 por A2DP | 19–21 kB; mínimo de 10,7 kB |
| Antes de estos ajustes, en reposo | 19 kB, y el TLS fallaba |

Con la microSD montada, medido el 19 de diciembre de 2026: 59 kB en reposo. Montarla cuesta unos 7 kB (la caché del volumen, de 4 kB, y el contexto de FAT). Antes costaba unos 17 kB, porque cada uno de los 3 archivos abiertos posibles reservaba otros 4 kB de caché; al reproducir desde la tarjeta quedaban 3 kB y A2DP no llegaba a enviar audio. Ahora los archivos no tienen caché propia (`CONFIG_FATFS_PER_FILE_CACHE` desactivado) y `SD.begin` admite 2 abiertos. `TD BENCH` decodifica un MP3 mono de 44,1 kHz desde la tarjeta a 5,4 veces el tiempo real. Reproduciéndolo por A2DP desde la microSD quedan 13,3 kB de 8 bits libres (mínimo 8,8 kB), y sus 46,5 s llegan enteros y sin faltas.

`SD.begin` admite 5 archivos abiertos: con 2, listar la carpeta mientras sonaba un audio fallaba con «no free file descriptors», y abrir un audio mientras la web pedía la lista también. `MediosFs::revisarSd` vuelve a montar la tarjeta si `/sd/mp3` deja de responder (tarjeta cambiada en marcha o metida después de arrancar), como mucho cada 10 s y nunca con un audio suyo abierto. El remontaje en marcha está sin probar.

Un análisis que falla por falta de memoria (por ejemplo, al pedir la lista mientras suena un audio) no se guarda en `audios.json`: el audio sale como «sin analizar todavía» y se analiza en la siguiente lista. Antes se guardaba como no válido y la web dejaba de ofrecerlo.

El anillo de audio (20 kB) va a la IRAM, guardando cada muestra estéreo en una palabra de 32 bits. El decodificador (31,7 kB) y A2DP ocupan la DRAM. Las pilas se recortaron con lo medido en `pila_libre` de `/diag` durante TLS y audio:

| Tarea | Pila | Pico de uso medido |
|---|---|---|
| Spotify | 8 kB | 5 kB |
| Web | 6 kB | 3,5 kB |
| MP3 | 4 kB | 1,6 kB |
| Bucle principal | 6 kB | 3,1 kB |
| BTC | 3 kB | 1,4 kB |
| BTU | 3,5 kB | 1,6 kB |

Los cambios en la configuración de ESP-IDF están en [`../herramientas/sdkconfig.py`](../herramientas/sdkconfig.py), que genera `sdkconfig.defaults` desde la configuración de Arduino 2.0.17:

- Bluetooth solo BR/EDR, sin BLE, SPP ni HFP.
- La biblioteca devuelve al heap la memoria del controlador reservada para BLE.
- Sin PSRAM, que esta placa no tiene.
- mbedTLS con búferes dinámicos. Para eso hubo que quitar DTLS, que no se usa.
- Búferes de transmisión wifi dinámicos y menos búferes de recepción.
- FAT sin caché por archivo, para la microSD.
- Pilas de Bluedroid y del bucle principal ajustadas a lo medido.
- El anillo de audio y el decodificador solo existen mientras hay un MP3 abierto.

`compilar.sh` comprueba que Kconfig aplicó todos los cambios.

Un TLS no cabe junto al audio local, y el coordinador nunca los solapa: al poner una tarjeta local, primero pausa Spotify y después abre el MP3; al volver a Spotify, cierra el MP3 antes de llamar. Mientras hay un MP3 abierto, la web responde «Espera a que termine el audio de la placa» a las consultas a Spotify.

Rendimiento con wifi y Bluetooth activos, medido con `TD BENCH`, que decodifica sin enviar audio:

| MP3 | Velocidad | Paso más lento |
|---|---|---|
| Voz mono a 22 kHz y 48 kbps | 10,1 veces el tiempo real | 12,5 ms |
| Estéreo a 44,1 kHz y 128 kbps | 4,9 veces el tiempo real | 23 ms |

El anillo da 116 ms de margen.

## Compilar y probar

PlatformIO debe ejecutarse con Python 3.12 o anterior: el gestor de componentes de ESP-IDF 4.4 no funciona con 3.15. `compilar.sh` lo busca en `~/.local/venvs/esp39/bin/pio`; para otra ruta, `PIO=/ruta/a/pio herramientas/compilar.sh`. La instalación paso a paso está en [el manual](../docs/manual.md#3-instalar-el-programa-en-la-placa).

```sh
herramientas/compilar.sh           # pruebas sin placa, parches, sdkconfig y las tres imágenes con tamaños
herramientas/compilar.sh pruebas   # solo las pruebas en el ordenador
herramientas/compilar.sh firmware  # solo prepara y compila el firmware
cd firmware && pio run -t upload   # instalar en la placa
```

ESP32-A2DP se clona en `lib/` en el commit `83ea80a3` y se le aplica [`a2dp.patch`](a2dp.patch): arranque sin exploración, conexión a una dirección concreta, exploración bajo demanda, estado de la pila y aviso de autenticación fallida. La biblioteca es de Phil Schatzmann, bajo [Apache 2.0](../pruebas/LICENSE-ESP32-A2DP). minimp3 lleva un cambio para tener su memoria de trabajo de 16 kB en el heap en lugar de en la pila.

## Instalar y migrar desde MicroPython

1. Haz una copia de la flash: `python herramientas/tocadiscos.py copia ../tocadiscos-privado/flash.bin`. Lee los 4 MB dos veces a 115.200 baudios, unos 12 minutos, y compara. Si la placa aún tiene MicroPython, usa `esptool.py read_flash`. Copia también sus JSON con `mpremote fs cp :wifi.json :auth.json :cards.json :vinculos.json <carpeta>`. Todo eso contiene credenciales: guárdalo fuera de Git y con permisos 600.
2. Instala: `esptool.py erase_flash` y `pio run -t upload`.
3. Migra: `python herramientas/tocadiscos.py migrar <carpeta>`. Copia los JSON sin cambiar su formato y reinicia la placa. La colección v1 se lee y se convierte a v2 al guardar desde la web. Títulos, artistas, UID, altavoz y portadas se conservan: la clave de portada de las fichas de Spotify sigue siendo su identificador.

La consola por USB (`herramientas/tocadiscos.py`) no necesita red. Abrir el puerto reinicia la placa. La herramienta mantiene DTR y RTS en reposo: en esta placa DTR está cableado a GPIO0, y una pulsación breve de BOOT alterna la música.

`TD LS` lista también la microSD (raíz y `/mp3`, con los archivos que la lista de audios salta por el nombre, como los `._*` que crea macOS). `TD AUDIOS` ejecuta la misma lista de audios que la web y muestra id, bytes, duración, si es válido y el motivo si no lo es.

`TD DIAG` (lo usa `tocadiscos.py diagnostico`) devuelve en JSON el estado del lector NFC con su versión, la microSD con tipo y tamaño, los dos botones y la tarjeta apoyada. La primera orden vuelve a preguntar al lector y, si no estaba, a la microSD. Las siguientes solo leen el estado y reintentan el lector si se cayó, sin las esperas crecientes del sondeo normal. Mientras dura el diagnóstico (60 s desde la última orden, o hasta `TD DIAG FIN`), las tarjetas y el botón no llegan al coordinador.

| Orden | Qué hace |
|---|---|
| `info`, `ls`, `get`, `put` | Diagnóstico y archivos. `get wifi.json` y `get auth*.json` exigen `--secreto`. Tras un `put` la placa se reinicia para aplicarlo. |
| `audio <mp3> [id]` | Sube un MP3 a unos 8 kB/s (481 kB en 57 s). Desde la web por wifi es más rápido y no hace falta el Mac. |
| `wifi <SSID>`, `spotify <CLIENT_ID>` | Provisión. `wifi` añade la red a las que ya hay y la placa la asigna al lugar actual. `spotify` conecta la cuenta del lugar actual. Desde la web se hace lo mismo sin el Mac. |
| `vincular` | Aprueba el navegador que pulse Vincular en el minuto siguiente. Sustituye a mantener BOOT cuando la caja está cerrada (#8). |
| `tls` | Consulta los altavoces de Spotify y mide la memoria. No reproduce nada. |

## Copias de la configuración

Instalar el firmware (`pio run -e esp32 -t upload`) solo escribe la aplicación: LittleFS, con las fichas, lugares, vínculos, wifi y cuentas, no se toca. Aun así, `copia_previa.py` copia antes de cada instalación todos los JSON de la placa a `../tocadiscos-privado/copias/<fecha>/` (fuera de Git, porque llevan claves; se guardan las 30 últimas). Si la copia falla, no se instala; para una placa sin firmware C++, `TOCADISCOS_SIN_COPIA=1`. A mano: `herramientas/tocadiscos.py respaldo`. Para devolver un archivo: `tocadiscos.py put <copia>/cards.json`. `config/cards.json` y `config/lugares.json` guardan en el repo la última configuración sin secretos.

Lo que sí borra la configuración: `pio run -t erase`, `pio run -t uploadfs` y cambiar `particiones.csv`.

## Botón

Pulsador entre D33 y GND (o BOOT), configurable en Ajustes:

| Opción | Suena algo | Pausado a medias | Acabado o nada |
|---|---|---|---|
| Seguir (por defecto) | Pausa | Reanuda | Música del artista de la última canción; si no hay ninguna, una ficha de Spotify al azar |
| Al azar | Pausa | Reanuda | Una ficha de Spotify al azar |
| Pausa y reanuda | Pausa | Reanuda | La última ficha elegida, o la primera |
| Desactivado | — | — | — |

Con «seguir» y «al azar», el botón pausa cualquier cosa que suene en el Echo, aunque no la haya puesto la placa. Si suena un audio de la placa, pausa y reanuda ese audio. Cada pulsación aceptada suena con la melodía de aceptada. Mientras Spotify responde, o antes de 1,5 s desde la anterior, pulsar no hace nada. Tras una canción suelta, Spotify se para o sigue con su reproducción automática, según la cuenta; el botón sirve para seguir.

## Zumbador

Módulo pasivo en D25 (se activa a nivel bajo), tocado por PWM: cada aviso es una melodía corta. Aceptada: do y sol, subiendo. Bloqueada: sol y do grave, bajando. Desconocida: tres notas agudas. Error: dos notas graves. Las notas están en `Zumbador::melodia` (`src/nucleo/avisos.cpp`). Por el puerto serie, `TD BEEP` toca las cuatro y `TD BEEP <Hz>` una nota de medio segundo. Un zumbador activo también suena, con su tono propio.

## Tarjetas: qué pasa al quitarla y al cambiarla

En Ajustes → «Tarjetas, avisos y volumen», «Al quitar la tarjeta» tiene tres opciones:

| Opción | Al quitar la tarjeta | Otra tarjeta mientras suena |
|---|---|---|
| Se pausa (por defecto) | Pausa a los 2 s | La cambia al momento |
| Sigue hasta el final | La canción sigue | La cambia al momento |
| Sigue hasta el final y no se cambia | La canción sigue | Pitido de rechazo y sigue la canción, hasta que acaba |

Con «no se cambia», un adulto la para pulsando la canción en Colección, el botón BOOT o el pulsador externo (D33 a GND, hace lo mismo que BOOT); después cualquier tarjeta vale. Volver a poner la tarjeta que suena no la reinicia.

Una ficha de Spotify puede ser una canción, una lista o un álbum: en la web se pega su enlace y la placa guarda el tipo. Una lista o álbum se comporta como una canción: con «no se cambia», el bloqueo dura lo que la canción que suena al ponerla; con «se pausa», quitar la tarjeta pausa la lista aunque vaya por otra canción. Si la pausó la placa, al volver a ponerla retoma la misma canción y posición; si esa canción ya no está en la lista, empieza desde el principio. El orden (aleatorio o no) es el que tenga la cuenta de Spotify.

El fin de una canción de Spotify se calcula con la duración que devuelve Spotify al confirmar la orden, más 3 s, sin consultar después. Si Spotify no da la duración, se suponen 6 minutos. Si alguien la para con la voz o desde la app, el bloqueo dura hasta ese fin calculado.

La tarjeta manda sobre la cuenta: si en ella suena otra cosa, en cualquier dispositivo, la canción de la tarjeta la sustituye. Un audio de la placa pausa también lo que suene en el Echo. Una pausa del tocadiscos nunca para música que no haya puesto él.

### Tiempo de respuesta

Cada petición HTTPS a Spotify abre una conexión nueva: ~1 s de conexión TLS en el ESP32 y 0,05–0,25 s de respuesta. Una tarjeta de Spotify hace una sola petición, el play:

- el identificador del Echo se guarda; si Spotify responde 404, se busca otra vez y se repite;
- no se consulta qué suena antes de reproducir, porque la tarjeta lo sustituye. Si la placa pausó esa pista, la retoma donde la dejó; si no lo sabe (tras reiniciar), empieza desde el principio. Solo se consulta si la pista propia podría estar sonando, para no reiniciarla;
- en reposo, cada minuto (a los 5 s tras arrancar), se renueva el token antes de que caduque y se localiza el Echo.

Medido en la placa: 1,1 s desde la lectura hasta que Spotify acepta el play, frente a 3,1 s con las tres peticiones de antes (4,6 s si además tocaba renovar el token). Después, el Echo tarda en sonar lo suyo. El registro serie muestra el tiempo de cada petición. Mantener abierta la conexión TLS bajaría el play a ~0,2 s, a cambio de ~40 KB de memoria.

## Lugares

La placa puede vivir en varias casas, hasta cuatro. Cada lugar guarda sus wifis (hasta cuatro), su Echo de Spotify, su altavoz Bluetooth y su cuenta de Spotify. Al encenderse, la placa busca redes y se conecta a la conocida con más señal. El lugar de esa red pasa a ser el actual, y con él su Echo, su altavoz y su cuenta. Sin ninguna red conocida a la vista se queda el último lugar: los audios de la placa siguen sonando por Bluetooth si ese altavoz está cerca. Las tarjetas son las mismas en todos los lugares.

| Archivo | Contenido |
|---|---|
| `lugares.json` | Lugares con su nombre, su Echo y los nombres de sus wifis. Sin secretos. |
| `wifi.json` | Todas las redes con su clave: `[[ssid, clave], …]`. Secreto. |
| `auth-<lugar>.json` | Cuenta de Spotify del lugar: `[client_id, refresh_token]`. Secreto. |
| `bt-<lugar>.json` | Altavoz Bluetooth del lugar. |

En el primer arranque con esta versión, la configuración anterior pasa al lugar «Casa». Un `auth.json` o `bt.json` que llegue por USB (`tocadiscos.py spotify`, `put` o `migrar`) se asigna al lugar actual al arrancar. Al cambiar de altavoz en un lugar, las claves de vínculo del anterior solo se borran si ningún otro lugar lo usa.

Para preparar otra casa desde la web, en Ajustes → Lugares:

1. **Añadir lugar** y **Añadir wifi** con el nombre y la clave de su red. Se puede hacer desde casa.
2. **Conectar Spotify** con la cuenta de esa casa. Se puede hacer desde cualquier sitio:
   - Abre el enlace en el móvil, entra con esa cuenta y acepta.
   - Spotify redirige a `http://127.0.0.1:8989/login`, que en el móvil no carga.
   - Copia esa dirección y pégala en la web: la placa termina el acceso por PKCE.
   - La cuenta debe ser Premium y estar dada de alta como usuario en la aplicación de Spotify para desarrolladores.
3. Ya en esa casa: elige su Echo en **Echo de Spotify en este lugar** y empareja su altavoz Bluetooth.

Pendiente: una red propia de la placa para configurar el wifi en una casa desconocida sin ordenador.

## Altavoz Bluetooth emparejado

La placa se anuncia por Bluetooth como «Tocadiscos». Para otro nombre, guarda una línea de hasta 30 bytes en `nombre.txt` y envíala con `python herramientas/tocadiscos.py put nombre.txt`.

El altavoz de cada lugar (nombre y dirección) se guarda en `bt-<lugar>.json`. Las claves del vínculo viven en la partición NVS, que también guarda la clave del wifi. Para conservar el emparejamiento ante un borrado de la flash, copia esa partición fuera de Git, porque contiene claves:

```sh
esptool.py --baud 115200 read_flash 0x9000 0x5000 ../tocadiscos-privado/nvs.bin    # copiar
esptool.py --baud 115200 write_flash 0x9000 ../tocadiscos-privado/nvs.bin          # restaurar
python herramientas/tocadiscos.py put ../tocadiscos-privado/copias/<fecha>/bt-casa.json
```

Si el Echo también olvidó el vínculo, hay que emparejar de nuevo: decir «Alexa, empareja Bluetooth» y pulsar Buscar en Ajustes. El Echo sale del modo de emparejamiento al cabo de poco, así que hay que elegirlo enseguida.

## Volver a MicroPython

1. Antes de borrar, guarda el token actual: `python herramientas/tocadiscos.py get auth-casa.json ../tocadiscos-privado/auth-actual.json --secreto`. Spotify rota el token de refresco y el de la copia antigua puede haber caducado.
2. Restaura la flash completa: `esptool.py --baud 115200 write_flash 0 ../tocadiscos-privado/flash-micropython-a.bin`.
3. Copia el token: `mpremote fs cp ../tocadiscos-privado/auth-actual.json :auth.json`, y reinicia.

Las fichas de audio local no existen en MicroPython. Exporta la colección desde la web antes de volver, para no perderlas.

## Resultados en la placa · 17 de diciembre de 2026

Con el Echo Dot Salón, desde la web:

| Prueba | Resultado |
|---|---|
| Spotify: reproducir, pausar y reanudar Doble Vida | Confirmado en 5,2–5,6 s cada orden |
| Emparejamiento | Explorar, elegir y conectar en 7 s. Tras reiniciar el ESP32, reconecta sin volver a emparejar. |
| Voz (9,5 s), canción 3 (1:07) y canción 2 (2:05) desde la flash | Enteras, duración exacta, cero faltas y fin natural. La web respondió en 0,4 s durante el audio. |
| Saltitos de oído en las canciones | Bluedroid tira tramas si la radio no las envía a tiempo; el anillo nunca se vació. Mientras suena audio de la placa, la radio prioriza el Bluetooth sobre el wifi (`esp_coex_preference_set`). Tras el cambio, sin saltitos. |
| Pausa y reanudación del audio local | 0,18 s; continúa en su posición |
| Spotify sonando → cuento → Spotify | Cuento en 9,6 s (pausa Spotify, conecta Bluetooth). Vuelta en 5,6 s, cerrando el cuento. |
| Lector NFC (PN532 tipo HAT, SPI, SET0 L y SET1 H) | Detectado. Lee NTAG de 7 bytes y tarjetas de 4 bytes. Con la tarjeta apoyada, el PN532 alterna lecturas con y sin ella: se da por retirada tras 3 lecturas vacías seguidas (0,6 s). |
| Lugares | La configuración anterior pasa sola al lugar «Casa». Con un segundo lugar con un wifi inexistente, sigue en Casa tras reiniciar. Echo de Spotify, cuenta y altavoz Bluetooth del lugar funcionan. |
| Subida de MP3 por la web | Unos 90 kB/s |

## Resultados en la placa · 18 y 19 de diciembre de 2026

| Prueba | Resultado |
|---|---|
| Tarjeta NFC → Spotify | De la lectura a la orden aceptada, 1,1 s. Cambio inmediato al poner otra tarjeta. |
| Zumbador pasivo en D25 | Melodías de aceptada, bloqueada, desconocida y error, oídas. |
| Botón en D33 | Reproducir y pausar, cuatro pulsaciones seguidas correctas, unos 2,4 s cada una. |
| microSD por HSPI | Lector y tarjeta FAT32 de 8 GB detectados junto al PN532. Spotify por TLS funciona con la tarjeta montada; quedan unos 80 kB de memoria libre. |
| Audio desde la microSD por A2DP (19 dic) | MP3 mono de 44,1 kHz y 46,5 s desde `/mp3`: entero, 0 faltas, 13,3 kB libres mientras suena. |

## Pendiente de validación física

- microSD: cambiar la tarjeta con la placa encendida, audios en estéreo y de varios minutos, y decenas de archivos.
- Botón: seguir con el artista al acabar una canción.
- Tarjetas de lista y de álbum con el uso diario.
- Reinicio del Echo y corte de alimentación del ESP32 con cargador.
- Cambio real de casa y acceso a Spotify desde el móvil.
- Montaje en la caja.
- Una noche en reposo, pérdida de wifi y varias horas de uso.
