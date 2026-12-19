"""Prueba local ESP32. No requiere credenciales, no envía peticiones."""
import gc
import json
import network
from machine import Pin
from time import sleep_ms

ECHO = "Echo Dot Salón"

def orden(dispositivos, pista):
    candidatos = [d for d in dispositivos if d.get("name") == ECHO]
    if len(candidatos) != 1:
        return None
    d = candidatos[0]
    if d.get("is_restricted", True) or not d.get("id"):
        return None
    if len(pista) != 22 or not all(c in "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ" for c in pista):
        return None
    return (d["id"], json.dumps({"uris": ["spotify:track:" + pista]}))

def prueba():
    pista = "0"*22
    salon = dict(name=ECHO, id="simulado", is_restricted=False)
    otro = dict(name="Otro Echo", id="otro", is_restricted=False)
    assert orden([otro], pista) is None
    assert orden([salon,salon], pista) is None
    assert orden([dict(salon,is_restricted=True)], pista) is None
    assert orden([salon], "incorrecta") is None
    destino, cuerpo = orden([otro,salon], pista)
    assert destino == "simulado" and json.loads(cuerpo)["uris"] == ["spotify:track:"+pista]
    print("5 pruebas OK. Destino simulado:", ECHO)
    wifi = network.WLAN(network.STA_IF)
    wifi.active(True)
    try:
        print("Redes wifi detectadas:",len(wifi.scan()))
    finally:
        wifi.active(False)
    gc.collect()
    print("RAM libre:",gc.mem_free())
    print("BOOT simula una tarjeta. No se envia audio.")

if __name__ == "__main__":
    prueba()
    boton = Pin(0, Pin.IN, Pin.PULL_UP)
    anterior = 1
    while True:
        actual = boton.value()
        if actual != anterior:
            print("Retirada" if actual else "Tarjeta simulada", ECHO)
            anterior = actual
        sleep_ms(80)
