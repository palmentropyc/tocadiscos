# Manual: montar tu propio tocadiscos

Esta guía explica qué comprar, cómo cablearlo, cómo instalar el programa en la placa y cómo configurarlo. No hace falta soldar: todo va con cables de pinchar.

![El prototipo montado: ESP32, lector NFC, lector microSD, zumbador y botón sobre una protoboard](img/montaje.jpg)

## Índice

1. [Qué hace falta](#1-qué-hace-falta)
2. [Cablear](#2-cablear)
3. [Instalar el programa en la placa](#3-instalar-el-programa-en-la-placa)
4. [Configurar](#4-configurar)
5. [Uso diario](#5-uso-diario)
6. [Meterlo en una caja](#6-meterlo-en-una-caja)
7. [Si algo falla](#7-si-algo-falla)

## 1. Qué hace falta

### Lo que ya debes tener

- **Un altavoz con Spotify Connect.** Probado con un Amazon Echo Dot. Las tarjetas de Spotify hacen sonar la música en ese altavoz.
- **Una cuenta de Spotify Premium**, si quieres tarjetas de Spotify. Con una cuenta gratuita no funciona: Spotify solo deja controlar la reproducción desde fuera a las cuentas Premium.
- **Wifi de 2,4 GHz.** El ESP32 no se conecta a redes de 5 GHz.
- **Un ordenador con USB**, solo para instalar y configurar. Probado en macOS. En Linux debería funcionar igual. En Windows no está probado.

Para los audios propios (cuentos, canciones en MP3), el altavoz además debe aceptar audio por Bluetooth. El Echo Dot lo hace. Esos audios no pasan por Spotify: la placa los envía ella misma al altavoz.

### Piezas obligatorias

Casi todo se vende en packs de varias unidades. La última columna es la parte del pack que gasta un tocadiscos.

| Pieza | Para qué | La que se usó | Precio del pack | Lo que usa un tocadiscos |
|---|---|---|---|---|
| Placa ESP32 | El cerebro: wifi, Bluetooth y el programa | Ver [qué placa sirve](#qué-placa-esp32-sirve). Recomendada: [ELEGOO ESP-32, pack de 3](https://www.amazon.es/dp/B0D8T3N7HQ) | 17,99 € | 1 de 3: 6,00 € |
| Lector NFC PN532 | Lee las tarjetas | [Hailege PN532](https://www.amazon.es/dp/B0CJY2GQZ8), 1 unidad | 11,49 € | 11,49 € |
| Tarjetas NFC | Una por canción, lista o cuento | [30 tarjetas NTAG215](https://www.amazon.es/dp/B0GYPR1SF9) | 9,99 € | Las 30: 9,99 € (0,33 € cada una) |
| Protoboard y cables Dupont | Unen las piezas sin soldar | [Kit con 2 protoboards (400 y 830 puntos) y 240 cables](https://www.amazon.es/dp/B0CFY493RG) | 10,99 € | 1 protoboard y unos 30 cables: 5,50 € |
| Cargador USB y cable de datos | Alimentación | El cargador de un móvil | — | — |

### Piezas opcionales

| Pieza | Para qué | La que se usó | Precio del pack | Lo que usa un tocadiscos |
|---|---|---|---|---|
| Lector microSD | Guardar muchos audios propios. Sin él solo caben unos 5 minutos de cuentos en la propia placa. Ver [cuánto cabe](#cuánto-cabe) | [Módulo microSD SPI, pack de 3](https://www.amazon.es/dp/B0D8Q8N7NQ) | 6,23 € | 1 de 3: 2,08 € |
| Tarjeta microSD | Va en el lector. De 32 GB como máximo y en formato FAT32 | Ejemplo: [PNY microSDHC de 32 GB](https://www.amazon.es/dp/B07R59FHVG) | 5,99 € | 5,99 € |
| Botón | Pausar, reanudar y seguir con más música sin tarjeta | [Pulsador metálico de 12 mm, pack de 4](https://www.amazon.es/dp/B0HBV8MNQV) | 9,99 € | 1 de 4: 2,50 € |
| Zumbador | Pitidos al aceptar o rechazar una tarjeta | [Módulo zumbador pasivo de 3 pines, pack de 5](https://www.amazon.es/dp/B0D6SDRLKW) | 12,38 € | 1 de 5: 2,48 € |
| Caja | Para que quede recogido | De madera, de un bazar. Ver [el apartado 6](#6-meterlo-en-una-caja) | 7,50 € | 7,50 € |

Sin las piezas opcionales, el tocadiscos funciona igual con tarjetas de Spotify. No hay que cambiar nada en el programa: es el mismo con ellas y sin ellas.

### Cuánto cuesta

| | Comprando los packs enteros | Lo que usa un tocadiscos |
|---|---|---|
| Solo lo obligatorio | 50,46 € | 32,98 € |
| Con todo lo opcional y la caja | 92,55 € | 53,53 € |

- La primera columna es lo que pagas en la tienda. Los packs no se venden sueltos.
- La segunda es una cuenta teórica: reparte cada pack entre las unidades que trae. Sirve si vas a montar más de uno, si compras a medias con alguien o si ya tienes parte de las piezas.
- Con lo que sobra de los packs (dos placas, una protoboard, cables, dos lectores microSD, tres botones y cuatro zumbadores) sale un segundo tocadiscos comprando solo otro lector NFC, otra tarjeta microSD y otra caja: unos 25 €. Las 30 tarjetas se pueden repartir entre los dos.

### Otras cosas que hacen falta

No son piezas del tocadiscos y lo normal es tenerlas ya en casa:

- **Un cargador USB de móvil y su cable.** Cualquier cargador de 5 V vale: la placa consume poco. El cable tiene que tener el conector de tu placa: **micro-USB** en la ELEGOO y en la del prototipo, USB-C en otros modelos. También vale un puerto USB que dé corriente (el de una tele, una regleta con USB, una batería externa).
- **Ese mismo cable, si es de datos**, para instalar el programa desde el ordenador. Algunos cables solo cargan: con ellos la placa se enciende, pero el ordenador no la ve.
- **Cinta de doble cara o pegamento**, para fijar las piezas dentro de la caja.
- **Un taladro y una broca de 12 mm para madera**, solo si pones el botón en la caja. Con el mismo taladro se hace el agujero del cable.

**Sobre los enlaces.** Son los productos que se compraron para el prototipo, salvo la placa y la tarjeta microSD, que son ejemplos. No son enlaces de afiliado: nadie cobra si compras ahí. Todas las piezas son genéricas y se venden en cualquier tienda de electrónica, en AliExpress o en otras tiendas en línea. Los precios son los de Amazon España el 20 de diciembre de 2026 y cambian a menudo. La caja es de un bazar.

### Qué placa ESP32 sirve

Hay muchas placas parecidas. La que compres debe cumplir esto:

- **ESP32 «clásico»**: el módulo se llama ESP32-WROOM-32 (o ESP-WROOM-32, ESP-32S, ESP32-D0WD). Es el único de la familia que puede enviar audio por Bluetooth: tiene Bluetooth clásico (A2DP), el que usan los altavoces y los auriculares. En los anuncios suele poner «WiFi + Bluetooth de modo dual» y «doble núcleo».
- **No valen ESP32-S2, S3, C3, C6 ni H2**, aunque anuncien «Bluetooth 5». Solo tienen Bluetooth de bajo consumo (BLE), que no transmite audio a un altavoz, y el programa no está preparado para ellos.
- **4 MB de memoria flash o más.** 4 MB es lo normal en estas placas. Con una de 16 MB funciona igual, pero hoy el programa solo usa 4 MB.
- **Con conector USB** y chip conversor CP2102 o CH340. Casi todas lo llevan.

El prototipo usa una placa de 30 pines con CP2102 y micro-USB, del tipo que se vende como «ESP32 DevKit V1». Las de 38 pines también valen: tienen los mismos pines y algunos más. Los rótulos de los pines pueden variar un poco (D18, GPIO18, IO18 o solo 18).

Dos que cumplen estas características según su anuncio, aunque ninguna es la unidad con la que se probó:

- [ELEGOO ESP-32, pack de 3](https://www.amazon.es/dp/B0D8T3N7HQ): 30 pines y micro-USB, como la del prototipo. 17,99 €.
- [DollaTek ESP32 de 30 pines con CP2102](https://www.amazon.es/dp/B0CXT3978J): una sola placa. 8,99 €.

## 2. Cablear

Cablea siempre con el **USB desconectado**.

### Cómo funciona la protoboard

Los cables del kit con una punta hembra y otra macho hacen todo el trabajo: la hembra entra en un pin de la placa o de un módulo, y el macho se pincha en la protoboard. Dos machos pinchados en la misma fila y en la misma mitad quedan conectados entre sí.

- En cada fila, los 5 agujeros de una mitad están unidos. Las dos mitades están separadas por el canal central.
- Los raíles largos de los lados (líneas roja y azul) están unidos de arriba abajo. Se usan para repartir la alimentación: el rojo (+) lleva 3,3 V y el azul (−) lleva GND.

La placa ESP32 no se pincha en la protoboard: queda al lado, unida por los cables.

### Esquema

![Esquema de cableado](img/cableado.svg)

Los pines del ESP32 están dibujados por su rótulo, no por su posición real. Busca cada rótulo en tu placa.

### Paso 1. Alimentación (2 cables)

| Pin del ESP32 | Va a |
|---|---|
| 3V3 | Raíl + (rojo) |
| GND | Raíl − (azul) |

### Paso 2. Lector NFC (10 cables)

Antes de cablear, pon los dos interruptores pequeños del lector en modo SPI: **SET0 en L y SET1 en H**.

El lector tiene varias filas de pines. Se usa la columna de 8 pines rotulada SCK, MISO, MOSI, NSS, IRQ, RST, GND y 3V3 (los rótulos pueden estar en la cara de atrás).

| Pin del lector | Pin del ESP32 | Fila de la protoboard |
|---|---|---|
| SCK | D18 | 30 |
| MISO | D19 | 29 |
| MOSI | D23 | 28 |
| NSS | D27 | 27 |
| GND | — | Raíl − |
| 3V3 | — | Raíl + |

IRQ y RST quedan sin conectar. El número de fila da igual mientras los dos cables de cada señal estén en la misma fila y en la misma mitad.

Con esto ya se puede [instalar el programa](#3-instalar-el-programa-en-la-placa) y probar. Lo demás se añade cuando quieras.

### Paso 3. Lector microSD (opcional, 11 cables)

| Pin del lector | Pin del ESP32 | Fila de la protoboard |
|---|---|---|
| CS | D26 | 19 |
| SCK | D14 | 18 |
| MOSI | D13 | 17 |
| MISO | D32 | 16 |
| VCC | VIN (5 V) | 15 |
| GND | — | Raíl − |

Este lector lleva un regulador y necesita **5 V**, no 3,3 V. Por eso su VCC no va al raíl +, sino al pin de 5 V del ESP32.

Ese pin se rotula VIN, 5V o V5. En la placa del prototipo pone «VN» y está en una esquina, junto al conector USB y a un GND. Cuidado: en la otra punta de la placa hay otro pin «VN», al lado de «VP». Ese es una entrada de señal y no sirve.

La tarjeta microSD debe estar en FAT32. Los audios van en una carpeta `mp3` en la raíz.

### Paso 4. Zumbador (opcional, 4 cables)

| Pin del módulo | Pin del ESP32 | Fila de la protoboard |
|---|---|---|
| I/O | D25 | 10 |
| VCC | — | Raíl + |
| GND | — | Raíl − |

El programa está hecho para un zumbador **pasivo** en módulo de 3 pines que se activa a nivel bajo, como el de la lista. Con él toca melodías cortas de dos o tres notas.

### Paso 5. Botón (opcional, 2 cables)

El botón une el pin **D33** con **GND** al pulsarlo. Da igual qué borne va a cada pin.

- Con un pulsador de bornes de tornillo, como el de la lista: atornilla el macho de un cable en cada borne y enchufa las hembras directamente en D33 y en un GND del ESP32. No pasa por la protoboard.
- Con un pulsador pequeño de 4 patas: pínchalo cruzando el canal central de la protoboard y lleva D33 a la fila de una pata y GND a la fila de la otra, como en el esquema.

Las placas suelen tener dos pines GND. Uno alimenta el raíl − y el otro queda libre para el botón.

## 3. Instalar el programa en la placa

Se hace una vez, desde el ordenador.

### Preparar el ordenador

Hace falta `git`, Python entre 3.9 y 3.12 y unos 3 GB libres en el disco. Con un Python más nuevo, PlatformIO no consigue compilar este proyecto.

```sh
git clone https://github.com/palmentropyc/tocadiscos.git
cd tocadiscos
python3.12 -m venv ~/.venvs/tocadiscos
source ~/.venvs/tocadiscos/bin/activate
pip install platformio esptool
```

### Compilar

```sh
PIO=$(which pio) herramientas/compilar.sh firmware
```

La primera vez descarga el compilador y las bibliotecas (unos 2 GB) y compila todo: tarda un buen rato, según la conexión y el ordenador. Las siguientes veces va mucho más rápido. Al final debe salir una línea que empieza por `firmware · RAM:`.

### Instalar

Conecta la placa por USB y ejecuta:

```sh
cd firmware
TOCADISCOS_SIN_COPIA=1 pio run -e esp32 -t upload
cd ..
```

- Si se queda en `Connecting....`, mantén pulsado el botón BOOT de la placa hasta que empiece a escribir.
- `TOCADISCOS_SIN_COPIA=1` solo se pone esta primera vez. En las siguientes instalaciones, quítalo: antes de instalar se guarda sola una copia de tu configuración.

### Comprobar

```sh
python herramientas/tocadiscos.py info
```

Debe responder con un bloque de datos donde aparezca `"nfc": true`. Si conectaste la microSD con una tarjeta dentro, también `"sd": true`.

Para revisar todo el cableado, pieza a pieza, usa la prueba guiada:

```sh
python herramientas/tocadiscos.py diagnostico
```

Comprueba el lector NFC y la microSD, toca tres notas con el zumbador, te pide que pulses el botón y que acerques una tarjeta. Al final, durante 20 s, avisa si el lector se cae mientras mueves los cables uno a uno con el dedo. Así se encuentran los falsos contactos, habituales con cables Dupont. Mientras dura la prueba, las tarjetas y el botón no reproducen nada. Si falla algo, dice qué cables revisar.

La herramienta busca la placa en `/dev/cu.usbserial-0001`. Si la tuya está en otro puerto (en Linux suele ser `/dev/ttyUSB0`), indícalo así:

```sh
export TOCADISCOS_PUERTO=/dev/ttyUSB0
```

## 4. Configurar

### Wifi

```sh
python herramientas/tocadiscos.py wifi "NombreDeTuWifi"
```

En un Mac coge la clave del llavero. En otros sistemas la pregunta. La placa se reinicia y se conecta.

### Aplicación de Spotify

Spotify exige registrar una «aplicación» para usar su API. Es gratis y se hace una vez:

1. Entra en [developer.spotify.com/dashboard](https://developer.spotify.com/dashboard) con tu cuenta y crea una aplicación.
2. En **Redirect URIs** pon exactamente `http://127.0.0.1:8989/login`.
3. En las API que usará, marca **Web API**.
4. Si la cuenta de Spotify que va a sonar no es la misma con la que has creado la aplicación, añade su correo en **User Management**.
5. Copia el **Client ID**.

Después conecta la cuenta:

```sh
python herramientas/tocadiscos.py spotify TU_CLIENT_ID
```

Se abre el navegador para que aceptes el acceso. La placa guarda el permiso y lo renueva sola.

### Vincular el móvil

1. Con el móvil o el ordenador en la misma wifi, abre **http://tocadiscos.local/**.
2. Pulsa **Vincular navegador**.
3. Antes de un minuto, mantén pulsado 2 segundos el botón BOOT de la placa, o tu botón externo.

<img src="img/web-vincular.png" width="300" alt="Pantalla inicial de la web con el botón Vincular navegador">

Solo los navegadores vinculados pueden cambiar cosas. Si la caja está cerrada, `python herramientas/tocadiscos.py vincular` hace lo mismo por USB.

### Elegir el altavoz

En **Ajustes → Echo de Spotify en este lugar**, pulsa **Buscar dispositivos** y elige tu altavoz. Si no aparece, pon antes una canción en él desde la aplicación de Spotify.

<img src="img/web-ajustes-lugar.png" width="300" alt="Ajustes: lugares, Echo de Spotify, audios en la placa y altavoz Bluetooth">

### Añadir tarjetas

En **Colección → ＋ Añadir ficha**:

1. Pega el enlace de Spotify de una **canción, una lista o un álbum** (en Spotify: Compartir → Copiar enlace). O pulsa **♫ Usar canción actual de Spotify**.
2. Escribe un título.
3. Pulsa **Leer tarjeta** y acerca una tarjeta NFC al lector.
4. Guarda.

<img src="img/web-coleccion.png" width="300" alt="Colección con las fichas y sus portadas"> <img src="img/web-ficha.png" width="300" alt="Editor de una ficha: enlace de Spotify, título y botón Leer tarjeta">

A partir de ahí, esa tarjeta pone esa música. En la pestaña **Imprimir**, la web saca portadas del tamaño de la tarjeta para pegarlas encima.

Las capturas de esta guía usan datos de ejemplo.

### Audios propios (opcional)

Para cuentos o canciones en MP3 que suenan por Bluetooth:

1. En **Ajustes → Altavoz Bluetooth de este lugar**, di «Alexa, empareja Bluetooth», pulsa **Buscar** y elige tu Echo enseguida.
2. Al añadir una ficha, elige **Audio guardado en la placa (Bluetooth)** y sube el MP3 ahí mismo. Se guarda en la memoria de la placa.
3. Con microSD: los MP3 no se suben desde la web. Cópialos desde el ordenador a una carpeta `mp3` en la raíz de la tarjeta. El nombre del archivo, sin `.mp3`, es su identificador: solo minúsculas, números, `-` y `_`, hasta 32 caracteres (por ejemplo, `cuento-luna.mp3`). Con la tarjeta puesta en el lector, esos audios aparecen en la misma lista que los de la placa al crear la ficha con **Audio guardado en la placa (Bluetooth)**. Si no salen, o salen como «sin analizar todavía», pulsa **Actualizar lista** en Ajustes cuando no esté sonando ningún audio de la placa. macOS deja junto a cada MP3 un archivo oculto que empieza por `._`; la placa lo ignora.

#### Cuánto cabe

| Dónde | Espacio | Música a 128 kbps | Cuentos (voz a 48 kbps) |
|---|---|---|---|
| Memoria de la placa, sin microSD | Unos 1,9 MB | 2 minutos | 5 minutos |
| microSD de 8 GB | 8 GB | Unas 2.300 canciones (140 horas) | Unas 370 horas |
| microSD de 32 GB | 32 GB | Unas 9.000 canciones (550 horas) | Unas 1.500 horas |

Las cuentas están hechas con canciones de 3 minutos y medio. Un MP3 a 128 kbps ocupa cerca de 1 MB por minuto.

En la práctica el límite no lo pone la tarjeta:

- Cada audio necesita su tarjeta NFC, así que con cualquier microSD sobra sitio. Una de 8 GB, o la más pequeña que encuentres, es suficiente.
- La placa guarda en su memoria la lista de todos los audios, y esa memoria es poca. Se ha probado con siete archivos, cuatro de ellos en la microSD. Con unas decenas no debería haber problema. Con cientos o miles no está probado, y la lista puede tardar mucho en cargar o no caber.
- Desde la web, cada MP3 puede ocupar hasta 6 MB. En la microSD no hay ese límite.

La reproducción está probada desde la memoria de la placa y desde la microSD (un MP3 mono de 44,1 kHz y 46 segundos, entero y sin cortes).

Para cambiar los audios de la microSD, desenchufa antes el tocadiscos. Si la sacas mientras suena un audio suyo, la reproducción falla.

Se han probado MP3 en mono a 22 kHz y 48 kbps, y en estéreo a 44,1 kHz y 128 kbps.

### Otros ajustes

En **Ajustes → Tarjetas, botón, avisos y volumen**:

| Ajuste | Opciones |
|---|---|
| Al quitar la tarjeta | Se pausa · Sigue hasta el final · Sigue hasta el final y no se cambia |
| Botón | Pausa, reanuda o sigue con el mismo artista · Pausa, reanuda o pone una ficha al azar · Pausa y reanuda la última ficha · Desactivado |
| Pitidos del zumbador | Sí o no |
| Volumen de los audios de la placa | Cinco niveles. No cambia el volumen del altavoz |

<img src="img/web-ajustes-boton.png" width="300" alt="Ajustes de tarjetas, botón, avisos y volumen">

Para niños pequeños va bien «Sigue hasta el final y no se cambia»: ponen la tarjeta, la quitan cuando quieren, y aunque pasen muchas tarjetas seguidas no cambia nada hasta que acaba la canción.

Si quieres que la placa se anuncie por Bluetooth con otro nombre que «Tocadiscos», escribe el nombre en un archivo `nombre.txt` y envíalo con `python herramientas/tocadiscos.py put nombre.txt`.

## 5. Uso diario

Una vez configurado, el ordenador ya no hace falta. Se enchufa, se conecta sola a la wifi y queda lista.

| Acción | Qué pasa |
|---|---|
| Poner una tarjeta | Suena su música, y sustituye lo que estuviera sonando. Tarda 1 o 2 segundos |
| Quitarla | Según el ajuste: se pausa a los 2 segundos o sigue hasta el final |
| Volver a ponerla | Sigue por donde iba |
| Poner otra | Cambia de música, salvo en el modo «no se cambia» |
| Pulsar el botón | Pausa o reanuda. Con la música acabada, sigue con algo parecido |

Melodías del zumbador:

| Sonido | Significado |
|---|---|
| Dos notas que suben | Tarjeta o botón aceptados |
| Dos notas que bajan | Bloqueada: está sonando una canción en el modo «no se cambia» |
| Tres notas agudas rápidas | Tarjeta sin ficha |
| Dos notas graves | Error: sin wifi, sin Spotify o altavoz no encontrado |

La placa puede usarse en varias casas, cada una con su wifi, su altavoz y su cuenta de Spotify: [Lugares](../firmware/README.md#lugares).

## 6. Meterlo en una caja

Sirve cualquier caja de madera, cartón o plástico. La del prototipo es de madera, de un bazar, y costó 7,50 €. Lo que hay que cuidar:

- **Nada de metal** entre el lector y la tarjeta. Una caja metálica no funciona.
- **El lector NFC va pegado por dentro a la tapa**, con la antena (la cara del dibujo NFC) hacia arriba. Lee a través de unos milímetros de madera o cartón: con una tapa de 3 a 5 mm va bien. Pruébalo con cinta adhesiva antes de fijarlo.
- **Un agujero para el cable USB** en un lateral. Si el conector de la placa queda cerca de la pared, el cable no tira de ella. Mide el conector de tu cable antes de taladrar: tiene que pasar entero.
- **El botón**, si lo pones, va en un agujero de 12 mm, hecho con una broca de 12 mm para madera. Se mete desde fuera y se aprieta por dentro con su tuerca.
- **Fija la placa, la protoboard y los módulos** con cinta de doble cara o con pegamento, para que los cables no se suelten al mover la caja. La protoboard ya trae adhesivo por debajo. Con cinta se puede desmontar; con pegamento, no.
- Antes de cerrar, pasa varias tarjetas y comprueba que las lee todas. Con el ordenador conectado, `python herramientas/tocadiscos.py diagnostico` revisa todo el cableado y avisa si algún cable se ha soltado al meterlo en la caja.

Hay una [plantilla de reparto para una caja de 16 × 11 cm](../montaje.svg), hecha antes de montar el prototipo. Tómala como idea, no como plano probado.

## 7. Si algo falla

| Síntoma | Causa probable |
|---|---|
| El LED de la placa no se enciende al enchufarla | Un cortocircuito en el cableado. Desenchufa, quita todos los cables, comprueba que la placa sola se enciende y vuelve a cablear por pasos |
| El ordenador no ve la placa | Cable USB solo de carga, o falta el controlador del chip CP2102 o CH340 |
| Algo no responde y no sabes qué cable es | `tocadiscos.py diagnostico` prueba cada pieza y dice qué revisar |
| `"nfc": false` | Interruptores del lector (SET0 en L, SET1 en H), o SCK, MISO, MOSI y NSS cambiados |
| `"sd": false` | No hay tarjeta, no está en FAT32, o el lector está alimentado a 3,3 V en vez de a 5 V |
| La web no abre en `tocadiscos.local` | Móvil en otra wifi, o red de 5 GHz. Prueba con la dirección IP que da `tocadiscos.py info` |
| La tarjeta se lee, pero no suena | El altavoz no está elegido en Ajustes, la cuenta no es Premium, o el correo no está en User Management de la aplicación de Spotify |
| El zumbador solo hace un clic | Es un zumbador activo, o VCC y GND están cambiados |
| Al instalar se queda en `Connecting....` | Mantén pulsado BOOT hasta que empiece |

Para ver qué hace la placa en cada momento:

```sh
cd firmware && pio device monitor
```

Ahí aparece cada tarjeta leída y cada petición a Spotify con su tiempo. Los detalles técnicos están en [la guía del firmware](../firmware/README.md).
