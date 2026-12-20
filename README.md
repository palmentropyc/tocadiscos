# Tocadiscos

Un tocadiscos de tarjetas para niños. Se pone una tarjeta encima de la caja y suena su canción, su lista o su cuento en el altavoz de casa. Se quita la tarjeta y se para.

Dentro hay una placa ESP32 con un lector NFC. Se monta sin soldar, con cables de pinchar. Las piezas obligatorias cuestan unos 50 € comprando los packs enteros, y con todo lo opcional y la caja, unos 93 €. Como los packs traen varias unidades, lo que gasta un tocadiscos son unos 33 € y 54 €.

![El prototipo: ESP32, lector NFC, lector microSD, zumbador y botón sobre una protoboard](docs/img/montaje.jpg)

**[Manual de montaje e instalación](docs/manual.md)**: qué comprar, cómo cablearlo, cómo instalar el programa y cómo configurarlo.

## Qué hace

- **Tarjetas de Spotify.** Una tarjeta puede ser una canción, una lista o un álbum. La placa pide la música a un altavoz con Spotify Connect, como un Amazon Echo. Hace falta Spotify Premium. Entre poner la tarjeta y la orden a Spotify pasa algo más de 1 segundo.
- **Tarjetas de audio propio.** Cuentos o canciones en MP3 guardados en la placa o en una microSD. La placa los envía al altavoz por Bluetooth.
- **Web local** en `http://tocadiscos.local/` para dar de alta las tarjetas desde el móvil, subir audios e imprimir portadas del tamaño de la tarjeta.
- **Pensado para niños pequeños.** Se puede elegir que la canción siga entera aunque se quite la tarjeta, y que no cambie aunque pasen diez tarjetas seguidas.
- **Botón y pitidos opcionales.** Un botón para pausar, reanudar y seguir con más música, y un zumbador que avisa de si la tarjeta se ha aceptado.
- **Varias casas.** Cada lugar tiene su wifi, su altavoz y su cuenta de Spotify. La placa elige el lugar por la wifi que encuentra al encenderse.

<img src="docs/img/web-coleccion.png" width="280" alt="La web del tocadiscos: colección de fichas"> <img src="docs/img/web-ficha.png" width="280" alt="Editor de una ficha">

## Qué necesitas

| Obligatorio | Opcional |
|---|---|
| Placa ESP32 clásica (ESP32-WROOM-32) | Lector y tarjeta microSD, para muchos audios propios |
| Lector NFC PN532 | Botón |
| Tarjetas NFC | Zumbador |
| Protoboard y cables Dupont | Caja de madera o cartón |

Además:

- un altavoz con Spotify Connect, una cuenta de Spotify Premium y wifi de 2,4 GHz;
- un cargador USB de móvil con el cable de tu placa (micro-USB en la recomendada);
- un ordenador para la instalación;
- cinta de doble cara o pegamento para fijar las piezas en la caja, y un taladro con broca de 12 mm si pones el botón.

La lista completa, con enlaces, precio de cada pack y coste por unidad, está en [el manual](docs/manual.md#1-qué-hace-falta).

## Estado

Es un prototipo que funciona en una casa, con una placa y un Echo Dot. Probado en esa placa:

- tarjetas de Spotify: reproducir, pausar al quitarla, reanudar y cambiar;
- audios propios desde la memoria de la placa, enteros y sin cortes;
- emparejamiento Bluetooth, que se recupera tras reiniciar;
- web, vinculación del navegador y subida de MP3;
- lector NFC, zumbador y botón de pausa y reanudación;
- microSD: detección y reproducción de un audio.

Sin probar todavía en la placa: cambiar la microSD con la placa encendida, seguir con el mismo artista desde el botón, el montaje en una caja, cortes de corriente y uso de varias horas. El detalle está en [la guía del firmware](firmware/README.md#resultados-en-la-placa--18-y-19-de-diciembre-de-2026).

La instalación solo se ha probado en macOS.

## Qué hay en el repositorio

| Carpeta | Contenido |
|---|---|
| [`docs/`](docs/manual.md) | Manual de montaje e instalación. |
| [`firmware/`](firmware/README.md) | El programa de la placa, en C++: Spotify, Bluetooth A2DP, MP3, web y NFC. Lleva pruebas que se ejecutan en el ordenador, sin placa. |
| [`herramientas/`](herramientas/) | `compilar.sh` prepara y compila. `tocadiscos.py` configura y mantiene la placa por USB, y trae una prueba guiada del cableado (`diagnostico`). |
| [`micropython/`](micropython/README.md) | Primera versión, en MicroPython y solo con Spotify. Se conserva como referencia. |
| [`pruebas/`](pruebas/README.md) | Prototipos de audio por Bluetooth que sirvieron de base al firmware. |
| [`RASPBERRY.md`](RASPBERRY.md) | Alternativa con Raspberry Pi y notas de las primeras pruebas. |

## Privacidad y seguridad

- La clave de la wifi y el permiso de Spotify se guardan solo en la placa. No están en este repositorio ni salen de tu red.
- La web usa HTTP sin cifrar dentro de tu red local. Úsala en una wifi de confianza y no la expongas a Internet.
- Solo los navegadores vinculados pulsando el botón de la placa pueden cambiar la configuración.

## Créditos

- [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP), de Phil Schatzmann, bajo [Apache 2.0](pruebas/LICENSE-ESP32-A2DP).
- [minimp3](https://github.com/lieff/minimp3), de lieff, en el dominio público (CC0).
- [ArduinoJson](https://arduinojson.org/), de Benoît Blanchon, bajo licencia MIT.
- Música de prueba de Kevin MacLeod (incompetech.com), bajo CC BY 4.0. Ver [los créditos](pruebas/mp3/CREDITOS.txt).

Este proyecto no tiene relación con Spotify ni con Amazon.

## Licencia

El código de este proyecto se publica bajo la licencia MIT. Ver [LICENSE](LICENSE). Las dependencias mantienen sus propias licencias, listadas en [Créditos](#créditos).
