"""DAOKAI B0B5D6NDM2 de disparo bajo. No conectar el SFM-27 desnudo."""
import time
from machine import Pin

ACTIVO=0
REPOSO=1-ACTIVO
salida=Pin(25, Pin.OUT, value=REPOSO)
patrones={'aceptada':(1,40),'bloqueada':(2,45),'desconocida':(3,40),'error':(1,130)}
ultimo=None

def aviso(evento):
    global ultimo
    ahora=time.ticks_ms()
    if ultimo is not None and time.ticks_diff(ahora,ultimo)<1200:
        return
    ultimo=ahora
    cantidad,duracion=patrones[evento]
    for i in range(cantidad):
        if i: time.sleep_ms(90)
        try:
            salida.value(ACTIVO)
            time.sleep_ms(duracion)
        finally:
            salida.value(REPOSO)

class Cambio:
    def __init__(self):
        self.pista=None
        self.inicio=None
        self.vacio=None

    def retirada(self):
        if self.vacio is None: self.vacio=time.ticks_ms()

    def presente(self,pista):
        # Llamar una vez al detectar una tarjeta nueva, no en cada sondeo.
        ahora=time.ticks_ms()
        libre=self.vacio is not None and time.ticks_diff(ahora,self.vacio)>=2000
        self.vacio=None
        if not pista:
            aviso('desconocida')
            return False
        if self.pista and self.pista!=pista and (not libre or time.ticks_diff(ahora,self.inicio)<10000):
            aviso('bloqueada')
            return False
        return True

    def confirmada(self,pista):
        self.pista=pista
        self.inicio=time.ticks_ms()
