# Tocadiscos de tarjetas para el Echo Dot Salón

16 de diciembre de 2026 · Alternativa Raspberry Pi y prueba previa con ESP32.

Un aparato, un cable de alimentación, sin mandos de volumen ni pantalla. Una tarjeta de PVC de 85 × 54 mm con una portada por encima. Al depositarla empieza una pista predefinida, al retirarla se detiene. Ignorar tarjetas desconocidas y lecturas repetidas. Esperar unos 500 ms de ausencia antes de parar para tolerar pequeños movimientos. Al arrancar con una tarjeta encima, esperar a que se retire y vuelva a ponerse.

## Cuándo merece la pena la Raspberry

Elegir la Raspberry si el Echo no aparece de forma fiable en la Web API después de dormir, si Spotify continúa con otras pistas o si se quieren reproducir cuentos MP3. La Raspberry ejecuta [Spotify Soloist](https://developer.spotify.com/personal/documentation/soloist/tutorials/getting-started) y envía el sonido al Echo por Bluetooth. El Echo actúa como altavoz A2DP. La reconexión automática tras reinicio y la convivencia con Alexa quedan por probar.

| Material | Precio observado |
|---|---:|
| [Raspberry Pi 3 A+ con pines, wifi y Bluetooth](https://www.tiendatec.es/raspberry-pi/gama-raspberry-pi/932-raspberry-pi-3-modelo-a-plus-652508442181.html) | 30,95 € |
| microSD Intenso Professional 32 GB | 12,10 € |
| Fuente Aukru micro-USB 5 V 3 A | 10,49 € |
| [HALJIA PN532 V3 con cable de cuatro vías](https://www.amazon.es/dp/B01NBSW0NU) | 12,99 € |
| [30 tarjetas rígidas NTAG215](https://www.amazon.es/dp/B0GYPR1SF9) | 9,99 € |
| [IKEA KUGGIS blanco y bambú, 18 × 13 × 8 cm](https://www.ikea.com/es/es/p/kuggis-caja-con-tapa-blanco-bambu-s69561282/) | 3,49 € |
| **Raspberry con caja de bambú** | **80,01 €** |
| **ESP32 disponible con cable y alimentador propios, sin microSD** | **26,47 €** |

Importes sin envío, fijaciones, impresión de portadas ni posibles cables adicionales. La cesta anterior incluía una Lumonic de 8,24 € en vez de la KUGGIS. Sin compras. La Zero 2 WH es otra opción con pines si baja de precio. Evitar la Zero W de primera generación. La caja oficial de la 3 A+ no tiene holgura comprobada para el lector.

## Montaje propuesto sin impresión 3D

- Marcar sobre la tapa un rectángulo redondeado de 86 × 55 mm. Centrar la antena del PN532 por debajo. Montar la placa de control desplazada al fondo de la base, sin metal tras la antena. Probar primero la lectura con la tapa y la portada reales, en ambas orientaciones y algo descentrada. Si el bambú atenúa demasiado, probar la [tapa blanca de plástico](https://www.ikea.com/es/es/p/kuggis-caja-con-tapa-blanco-s99561153/).
- Las dimensiones comerciales son exteriores. Verificar holgura del conector de alimentación, paso trasero con alivio de tracción, ventilación y estabilidad antes de fijar. La caja requiere adaptación y no es un juguete certificado. Asegurar la tapa con fijación que requiera herramienta, sin piezas desprendibles ni cable al alcance. Supervisar el uso y retirar tarjetas dañadas o con el adhesivo levantado.
- Con todo desconectado, verificar la serigrafía, el selector y los niveles de la variante recibida. Para UART HSU en una V3 compatible con lógica de 3,3 V, conectar TX del lector a RX de la placa y RX a TX, masa común y alimentación según el fabricante. No aplicar 5 V a los GPIO. En Raspberry usar GPIO15 RX y GPIO14 TX (pines físicos 10 y 8), activar UART y desactivar la consola serie sin desactivar Bluetooth. En el ESP de la foto usar RX2 GPIO16 y TX2 GPIO17. Comprobar si el conector viene soldado. [Manual de referencia V3](https://www.elechouse.com/elechouse/images/product/PN532_module_V3/PN532_%20Manual_V3.pdf).

## Prueba Raspberry antes de conectar el NFC

1. Instalar Raspberry Pi OS de 64 bits con PipeWire o PulseAudio, configurar wifi y emparejar el Echo como salida Bluetooth. Probar un archivo local a volumen bajo. Verificar que la salida seleccionada es el Echo antes de reproducir.
2. Obtener una clave personal de Soloist con Premium y cargar SOLOIST_API_KEY desde un entorno privado. No añadirla al proyecto. Descargar la versión ARM64 oficial. Ejecutar por separado desde el directorio del binario y con el mismo usuario.

```sh
./soloist --device-name "Tocadiscos" --api-key "$SOLOIST_API_KEY" --pair
./soloist --api-key "$SOLOIST_API_KEY" --single-track "spotify:track:$ID_PISTA"
mpv --no-video cuento.mp3
```

Durante el emparejamiento elegir Tocadiscos en Spotify Connect. ID_PISTA es el identificador de 22 caracteres. [Modo de pista única](https://developer.spotify.com/personal/documentation/soloist/features). Para cada UID autorizado iniciar solo su proceso y terminarlo al quitar o cambiar la tarjeta. No enviar una pausa global a la cuenta. Probar el final sin recomendaciones, otra sesión de Spotify, reinicio de ambos equipos y primera lectura a la mañana siguiente.

## Prueba ESP32 de coste cero

Placa física ESP32-D0WD-V3 rev. 3.1, 4 MB flash, CP2102, 30 pines. Se instaló MicroPython 1.29.0 y [main.py](main.py). Arranque verificado, cinco casos simulados correctos y 19 redes detectadas. BOOT simula presencia mientras se pulsa después del arranque. Solo imprime por serie a 115200. No hay credenciales en la placa, reproducción ni lectura física de NFC todavía.

El ESP32 sería el mando wifi. El Echo reproduce con Spotify Connect. El listado de la app de escritorio no garantiza el listado de la API. Para repetir desde el Mac, usar la aplicación personal existente `test` o crear una aplicación Web API en [Spotify Developers](https://developer.spotify.com/dashboard) con la redirección exacta http://127.0.0.1:8989/login. Usar solo el Client ID público. El script local usa PKCE y no guarda tokens. Primero consultar sin reproducir. La segunda orden sí inicia música.

```sh
python3 prueba_echo.py "$CLIENT_ID"
python3 prueba_echo.py "$CLIENT_ID" --echo "Echo Dot Salón" --pista "$ID_PISTA"
```

Consultar [dispositivos](https://developer.spotify.com/personal/documentation/web-api/reference/get-a-users-available-devices) tras horas sin usar el Echo, antes de despertarlo manualmente. Descartar destinos restringidos o ambiguos y no usar el reproductor predeterminado. Verificar [reproducción dirigida](https://developer.spotify.com/personal/documentation/web-api/reference/start-a-users-playback), que suena la versión exacta y que se detiene al terminar. Si funciona, implementar en el ESP32 wifi, HTTPS con validación de certificados, renovación de autorización, lectura de UID y pausa condicionada a la misma pista y destino. El Mac solo interviene en la prueba inicial.

## Prueba real del 16 de diciembre

Con el Echo Dot Salón inicialmente inactivo y sin restricciones, el Mac consultó la lista real por OAuth PKCE. El ESP32 conectado por USB recibió nombres, identificadores y restricciones, escogió el salón y generó la orden para [19 días y 500 noches](https://open.spotify.com/track/1eVq035E8nxGDfM1JBT7Vs) de Joaquín Sabina. El Mac envió la petición HTTPS. Spotify confirmó el destino y la pista a 1.530 ms y el avance a 8.658 ms. La app del Mac mostró la pausa en 0:09. No se comprobó acústicamente el altavoz. El primer script falló al interpretar la respuesta de pausa como JSON. Se corrigió para ignorar el cuerpo de los PUT y consultar el estado por GET.

Para repetir con la placa cargada y mpremote instalado en el mismo Python, usar solo si se quiere hacer sonar la canción durante unos segundos.

```sh
python3 puente.py "$CLIENT_ID" /dev/cu.usbserial-0001 1eVq035E8nxGDfM1JBT7Vs
```

[puente.py](puente.py) no guarda los tokens. La autorización de Spotify para la app puede revocarse en la cuenta. Quedan por validar el arranque autónomo del ESP32 sin Mac, la conexión HTTPS desde su wifi, la renovación de credenciales, el comportamiento tras una noche y el lector físico. No se necesita comprar la Raspberry para la siguiente prueba.

Actualización posterior: el ESP32 ya controla Spotify por wifi directamente. Ver [prueba de la placa](micropython/README.md) y el [firmware C++](firmware/README.md).
