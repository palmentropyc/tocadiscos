# Estado y relevo del prototipo · 16 de diciembre de 2026

Estos prototipos sirvieron de base al [firmware C++](../firmware/README.md), que ya integra A2DP, MP3, Spotify y la web en una sola imagen. El firmware MicroPython de entonces está en [`micropython/`](../micropython/README.md). Se restauró tras estas pruebas, se compararon los 4 MB de flash con la copia original y la web volvió a responder con HTTP 200. No se repitió la reproducción de Spotify después de esa restauración.

| Prueba | Resultado | Límite |
|---|---|---|
| [Voz PCM](voz/) | El Echo recibió la voz sintetizada. Se oyó baja. | Audio incrustado, con ganancia 0,5. |
| [Dos MP3](mp3/) | La placa descodificó y envió 15 segundos de cada tema. Se confirmó sonido y hubo cero faltas de datos registradas. | Dos archivos mono a 48 kbps dentro de una imagen temporal. Se necesitó reintentar la autenticación. |
| [Contenido de la microSD](sd/) | Se copiaron y se verificaron los tres MP3 en la tarjeta FAT32 de 8 GB. | La placa todavía no ha leído la tarjeta. El MP3-TF-16P no expone los archivos por UART. |

Los dos proyectos PlatformIO son independientes. En sus README se indican los pasos para obtener ESP32-A2DP, aplicar el parche de descubrimiento y compilar. El parche modifica la búsqueda de nombres y el intervalo de exploración de la biblioteca de Phil Schatzmann, bajo [Apache 2.0](LICENSE-ESP32-A2DP). El descodificador [minimp3](https://github.com/lieff/minimp3) se incluye en el proyecto MP3. Ver los créditos de [los originales](sd/CREDITOS.txt) y [las conversiones](mp3/CREDITOS.txt). El archivo 0001.mp3 es la locución sintética de prueba.

## Cómo continuar desde un ordenador

1. Leer [la guía del firmware C++](../firmware/README.md) y los tickets. Empezar por las pruebas en ordenador y la decisión de arquitectura. El cliente de Spotify y la web funcionan por separado del prototipo A2DP.
2. Compilar con `herramientas/compilar.sh`, que prepara la dependencia parcheada y compila los dos prototipos y el firmware. Compilar no exige conectar el dispositivo. Para ejecutar la prueba en la placa se sustituye el sistema existente. Una copia completa contiene credenciales y debe quedar fuera de Git.
3. Separar en cada ticket lo comprobado en ordenador de lo que requiere hardware. Quedan por validar la reconexión automática, la transición entre fuentes y la lectura física simultánea. El mapa de [dos buses SPI](mp3/README.md) es una propuesta.

## Orden de trabajo sugerido

| Fase | Tickets | Qué se puede demostrar sin hardware |
|---|---|---|
| Base | #9 Pruebas y #1 Firmware | Simuladores, compilación y presupuesto de flash. |
| Audio | #3 Reproductor y #2 Reconexión | Lectura, descodificación, cancelación y reintentos simulados. |
| Uso | #4 Cambio de fuente y #5 Web | Transiciones, migración de la colección y selección de audios. |
| Montaje | #6 NFC, #7 SD opcional y #8 Caja y avisos | Simular eventos y errores. La decisión de compra depende de la capacidad medida en #1 y #3. |
