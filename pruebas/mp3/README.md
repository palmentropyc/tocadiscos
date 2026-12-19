# Dos MP3 en la flash de un ESP32 clásico

Prueba autónoma de descodificación con minimp3 y transmisión Bluetooth A2DP. La imagen temporal sustituye a MicroPython. Guardar y verificar antes una copia completa de la flash fuera del repositorio. Contiene las credenciales privadas. Restaurarla al terminar. No incluye Spotify, wifi, NFC ni lectura de SD.

## Compilación con PlatformIO

```sh
git clone https://github.com/pschatzmann/ESP32-A2DP.git lib/ESP32-A2DP
git -C lib/ESP32-A2DP checkout 83ea80a3c8ea35d3da5707774ed9dc9fa5497482
git -C lib/ESP32-A2DP apply ../../scan.patch
pio run
```

En el puerto serie a 115200, identificar el Echo en FOUND mientras está en modo de emparejamiento. Enviar en una línea los 12 dígitos hexadecimales de la dirección en mayúsculas sin separadores seguidos del número de modo. El modo 1 reproduce 15 segundos de cada tema, 2 el primero completo y 3 ambos completos. Una prueba por reinicio. El contador under registra ocasiones en que la salida pidió datos sin haber muestras disponibles. La grabación musical se descodifica en la placa. Se generan dos canales iguales de 44100 Hz duplicando muestras mono de 22050 Hz.

## Propuesta de cableado separada para la siguiente fase

| Señal | PN532 SPI actual | microSD SPI propuesta |
| --- | --- | --- |
| SCK | D18 | D14 |
| MISO | D19 | D32 |
| MOSI | D23 | D13 |
| CS | D27 | D26 |

Para la SD usar HSPI con SPIClass y begin(14,32,13,26). Reservar VSPI al PN532. GND común y alimentación según módulo. Confirmar lógica de 3,3 V y pines soldados. Esta propuesta de pines está pendiente de prueba con los dos módulos reales.

## Resultado en la placa

En modo 1 se enviaron 330750 muestras mono por tema a 22050 Hz. El contador de falta de datos terminó en cero y la conexión se cerró al terminar. El usuario confirmó sonido. El primer intento de autenticación falló y en el segundo hubo conexión. El programa de la prueba no conserva los vínculos Bluetooth al restaurar la copia original de MicroPython. La integración con el resto de funciones y el arranque en frío sin intervención están pendientes.
