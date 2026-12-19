#!/usr/bin/env python3
"""Genera firmware/sdkconfig.defaults desde la configuración de Arduino 2.0.17.

El firmware compila Arduino como componente de ESP-IDF 4.4.7 para poder cambiar
opciones que el SDK precompilado de Arduino fija: con wifi y Bluetooth clásico a
la vez solo quedaban unos 19 kB libres. Los cambios están en CAMBIOS.
"""
import os
import re
import sys

BASE = os.path.expanduser('~/.platformio/packages/framework-arduinoespressif32/tools/sdk/esp32/sdkconfig')
DESTINO = os.path.join(os.path.dirname(__file__), '..', 'firmware', 'sdkconfig.defaults')

CAMBIOS = {
    # Sin PSRAM en esta placa
    'CONFIG_ESP32_SPIRAM_SUPPORT': None,
    # Bluetooth: solo BR/EDR para A2DP; sin BLE, SPP ni HFP
    'CONFIG_BTDM_CTRL_MODE_BTDM': None, 'CONFIG_BTDM_CTRL_MODE_BR_EDR_ONLY': 'y',
    'CONFIG_BT_BLE_ENABLED': None, 'CONFIG_BT_SPP_ENABLED': None, 'CONFIG_BT_HFP_ENABLE': None,
    'CONFIG_BLE_MESH': None, 'CONFIG_BT_NIMBLE_ENABLED': None,
    # Pilas: Arduino usa 8 kB en Bluedroid y en loop. Medido en la placa con
    # A2DP sonando y TLS: BTC usa 1,4 kB, BTU 1,6 kB y loop 3,1 kB.
    'CONFIG_BT_BTC_TASK_STACK_SIZE': '3072', 'CONFIG_BT_BTU_TASK_STACK_SIZE': '3584',
    'CONFIG_ARDUINO_LOOP_STACK_SIZE': '6144',
    'CONFIG_BT_ACL_CONNECTIONS': '2', 'CONFIG_BTDM_CTRL_BR_EDR_MAX_ACL_CONN': '2',
    # Wifi: menos búferes reservados
    'CONFIG_ESP32_WIFI_STATIC_RX_BUFFER_NUM': '5', 'CONFIG_ESP32_WIFI_DYNAMIC_RX_BUFFER_NUM': '16',
    'CONFIG_ESP32_WIFI_STATIC_TX_BUFFER': None, 'CONFIG_ESP32_WIFI_DYNAMIC_TX_BUFFER': 'y',
    'CONFIG_ESP32_WIFI_DYNAMIC_TX_BUFFER_NUM': '16', 'CONFIG_ESP32_WIFI_RX_BA_WIN': '4',
    # TLS: búferes solo mientras dura la sesión (DTLS lo impide y no se usa)
    'CONFIG_MBEDTLS_SSL_PROTO_DTLS': None, 'CONFIG_MBEDTLS_SSL_KEEP_PEER_CERTIFICATE': None,
    'CONFIG_MBEDTLS_DYNAMIC_BUFFER': 'y', 'CONFIG_MBEDTLS_DYNAMIC_FREE_PEER_CERT': 'y',
    'CONFIG_MBEDTLS_DYNAMIC_FREE_CONFIG_DATA': 'y', 'CONFIG_MBEDTLS_DYNAMIC_FREE_CA_CERT': 'y',
    'CONFIG_MBEDTLS_ASYMMETRIC_CONTENT_LEN': 'y', 'CONFIG_MBEDTLS_SSL_IN_CONTENT_LEN': '16384',
    'CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN': '4096',
    'CONFIG_LWIP_MAX_SOCKETS': '10',
    # microSD: sin caché propia por archivo (FF_FS_TINY). Con sectores de 4096
    # cada archivo abierto reservaba 4 kB además de los 4 kB del volumen; con la
    # SD montada quedaban 35 kB libres en vez de 65 y el decodificador no cabía.
    # (Sectores de 512 ahorrarían más, pero la biblioteca SD de Arduino no compila.)
    'CONFIG_FATFS_PER_FILE_CACHE': None,
    # Sin partición de volcado de fallos
    'CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH': None, 'CONFIG_ESP_COREDUMP_ENABLE_TO_NONE': 'y',
}
# Opciones que dependen de algo desactivado: se dejan a Kconfig
DERIVADAS = re.compile(r'^CONFIG_(ESP32_WIFI_STATIC_TX_BUFFER_NUM|SPIRAM_|BLE_MESH_|BTDM_BLE_|BT_GATT|BT_BLE_|BTDM_SCAN_DUPL|BTDM_MESH|'
                       r'BTDM_CTRL_BLE|BT_NIMBLE_|BLUFI|BT_SMP_|BT_HFP_|BT_SPP_|ESP_COREDUMP_|ESP32_SPIRAM_)')


def comprobar(efectiva):
    """Avisa si Kconfig descartó algún cambio por una dependencia."""
    valores = {}
    for linea in open(efectiva).read().splitlines():
        m = re.match(r'^(CONFIG_[A-Z0-9_]+)=(.*)$', linea)
        if m:
            valores[m.group(1)] = m.group(2)
    malos = [k for k, v in CAMBIOS.items() if valores.get(k) != v]
    for k in malos:
        print(f'{k}: esperado {CAMBIOS[k]}, efectivo {valores.get(k)}', file=sys.stderr)
    return 1 if malos else 0


def main():
    salida, vistos = [], set()
    for linea in open(BASE).read().splitlines():
        if linea.startswith('# Deprecated options'):
            break  # los nombres antiguos repiten opciones y anularían CAMBIOS
        m = re.match(r'^(?:# )?(CONFIG_[A-Z0-9_]+)(?:=(.*)| is not set)$', linea)
        if not m:
            continue
        k = m.group(1)
        if k in CAMBIOS:
            vistos.add(k)
            v = CAMBIOS[k]
            salida.append(f'{k}={v}' if v else f'# {k} is not set')
        elif not DERIVADAS.match(k):
            salida.append(linea)
    for k, v in CAMBIOS.items():
        if k not in vistos:
            salida.append(f'{k}={v}' if v else f'# {k} is not set')
    with open(DESTINO, 'w') as f:
        f.write('# Generado por herramientas/sdkconfig.py: no editar a mano\n' + '\n'.join(salida) + '\n')
    print(f'{len(salida)} opciones en {os.path.normpath(DESTINO)}', file=sys.stderr)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--comprobar']:
        sys.exit(comprobar(sys.argv[2]))
    main()
