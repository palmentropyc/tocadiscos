"""PN532 por SPI, sin librerías externas. Solo lectura ISO14443A."""
from machine import Pin, SPI
import time, binascii

class Lector:
    def __init__(self):
        self.cs=Pin(27,Pin.OUT,value=1)
        self.spi=SPI(2,baudrate=500000,polarity=0,phase=0,firstbit=SPI.LSB,
                     sck=Pin(18),mosi=Pin(23),miso=Pin(19))
        self.cs.off()
        time.sleep_ms(5)
        self.cs.on()
        if self.cmd(2,b'')[0]!=0x32: raise OSError('PN532')
        self.cmd(0x14,b'\x01\x14\x01')
        self.cmd(0x32,b'\x05\xff\x01\x00')

    def io(self,out,n=0):
        self.cs.off()
        try:
            time.sleep_us(20)
            self.spi.write(out)
            if n: return self.spi.read(n)
        finally:
            self.cs.on()
            time.sleep_us(30)

    def recv(self,n):
        for i in range(75):
            if self.io(b'\x02',1)==b'\x01':
                return self.io(b'\x03',n)
            time.sleep_ms(2)
        raise OSError('Espera NFC')

    def cmd(self,code,params):
        payload=bytes([0xd4,code])+params
        n=len(payload)
        self.io(b'\x01\0\0\xff'+bytes([n,-n&255])+payload+bytes([-sum(payload)&255,0]))
        if self.recv(6)!=b'\0\0\xff\0\xff\0': raise OSError('ACK')
        r=self.recv(64)
        n=r[3]
        if (r[:3]!=b'\0\0\xff' or not 2<=n<=57 or (n+r[4])&255
            or r[5]!=0xd5 or r[6]!=code+1 or sum(r[5:6+n])&255): raise OSError('Trama')
        return r[7:5+n]

    def scan(self):
        r=self.cmd(0x4a,b'\x01\x00')
        if not r[0]: return ''
        if len(r)<6 or r[5] not in (4,7,10) or len(r)<6+r[5]: raise OSError('UID')
        return binascii.hexlify(r[6:6+r[5]]).decode().upper()
