# Voz por Bluetooth en el ESP32 clásico

Experimento temporal independiente de MicroPython. Compilar con PlatformIO y pio run. La carga sustituye el sistema del tocadiscos. Antes de programar, guardar y verificar una copia completa de la flash y mantenerla fuera del repositorio porque contiene credenciales. Restaurar y verificar al finalizar.

voice.raw contiene la locución de prueba en PCM s16le mono a 22050 Hz. El programa duplica cada muestra y cada canal para entregar estéreo a 44100 Hz. No accede a la SD ni a Spotify.

Abrir el puerto serie a 115200. Pedir al Echo que empareje Bluetooth. Comprobar el nombre en FOUND y enviar al puerto la dirección del Echo elegido como 12 dígitos hexadecimales en mayúsculas sin separadores y con salto de línea. Mantener el Echo en modo de emparejamiento hasta la siguiente detección. El programa solicita la conexión, envía una vez la voz y se desconecta. END VOICE indica entrega a la pila local, sin confirmación acústica.

## Preparación previa a la compilación

Desde la carpeta del proyecto, ejecutar una vez antes de compilar para reproducir la búsqueda de la prueba.

```sh
git clone https://github.com/pschatzmann/ESP32-A2DP.git lib/ESP32-A2DP
git -C lib/ESP32-A2DP checkout 83ea80a3c8ea35d3da5707774ed9dc9fa5497482
git -C lib/ESP32-A2DP apply ../../scan.patch
pio run
```

## Resultado del 16 de diciembre de 2026

El Echo recibió la locución y se oyó muy baja. Se usó una ganancia de 0,5 en el código y se pidió volumen 2 al Echo. Para otra prueba, mantener bajo el volumen del Echo y cambiar samples[p/2]/2 por samples[p/2] para recuperar unos 6 dB sin amplificar por encima del original.

La prueba usa audio PCM en la flash. Quedan pendientes la lectura de ficheros, la reconexión entre sesiones y la convivencia con Spotify, la interfaz local y NFC. Restaurar la memoria original retira la vinculación local de prueba. Si el Echo recuerda Tocadiscos y falla el siguiente emparejamiento, retirar esa vinculación en Alexa antes de repetir.
