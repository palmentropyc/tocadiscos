import avisos as a
class Reloj:
    now=0
    @classmethod
    def ticks_ms(cls): return cls.now
    @classmethod
    def sleep_ms(cls,d): cls.now+=d
    @staticmethod
    def ticks_diff(x,y): return x-y
class Sonda:
    def __init__(self): self.log=[]
    def value(self,v): self.log.append(v)
t,p=a.time,a.salida
try:
    assert a.REPOSO==1 and p.value()==1
    a.time=Reloj
    a.salida=Sonda()
    for nombre,n in [('aceptada',1),('bloqueada',2),('desconocida',3),('error',1)]:
        a.salida.log=[]
        a.aviso(nombre)
        a.aviso(nombre)
        assert a.salida.log==[0,1]*n
        Reloj.now+=2000
    c=a.Cambio()
    assert c.presente('A')
    c.confirmada('A')
    assert not c.presente('B')
    c.retirada()
    Reloj.now+=3000
    assert not c.presente('B')
    Reloj.now+=12000
    assert not c.presente('B')
    c.retirada()
    Reloj.now+=1999
    assert not c.presente('B')
    c.retirada()
    Reloj.now+=2000
    assert c.presente('B')
    assert not c.presente(None)
    print('OK patrones, limitador, espera y retirada')
finally:
    a.time,a.salida,a.ultimo=t,p,None
    p.value(a.REPOSO)
