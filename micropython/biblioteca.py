"""Datos editables. Nunca se sirven archivos arbitrarios de la placa."""
import json, os, time, hashlib, binascii
from radio import read

def texto(s,n):
    if not isinstance(s,str) or len(s)>n or any(ord(c)<32 for c in s):
        raise ValueError('Texto demasiado largo o incorrecto')
    return s.strip()

def limpiar(obj):
    if not isinstance(obj,dict): raise ValueError('Formato incorrecto')
    echo=texto(obj.get('echo',''),64)
    cards=obj.get('cards')
    if not echo or not isinstance(cards,list) or len(cards)>60:
        raise ValueError('Elige un altavoz y usa hasta 60 tarjetas')
    nuevo=[]
    usados=set()
    for c in cards:
        if not isinstance(c,dict): raise ValueError('Tarjeta incorrecta')
        uid=texto(c.get('uid',''),20).upper()
        if uid:
            if len(uid) not in (8,14,20) or any(x not in '0123456789ABCDEF' for x in uid):
                raise ValueError('Identificador NFC incorrecto')
            if uid in usados: raise ValueError('Esa tarjeta ya está asignada')
            usados.add(uid)
        pista=texto(c.get('id',''),22)
        titulo=texto(c.get('title',''),80)
        if not titulo or len(pista)!=22 or not all(x in 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789' for x in pista):
            raise ValueError('Revisa el título y el enlace de Spotify')
        nuevo.append(dict(id=pista,title=titulo,artist=texto(c.get('artist',''),70),uid=uid))
    return dict(echo=echo,cards=nuevo)

def guardar(name,data):
    with open(name+'.new','w') as f: json.dump(data,f)
    os.rename(name+'.new',name+'.json')

def cargar():
    try: return limpiar(read('cards'))
    except OSError:
        return dict(echo='Echo Dot Salón',cards=[dict(title='Doble Vida',artist='Joaquín Sabina',uid='',id='2ARuQCjfOMW878sfb6yYty')])

def revision(data):
    return binascii.hexlify(hashlib.sha256(json.dumps(data).encode()).digest()[:8]).decode()

def huella(key):
    if len(key)!=48 or any(c not in 'abcdef0123456789' for c in key):
        return ''
    return binascii.hexlify(hashlib.sha256(key.encode()).digest()).decode()

class Acceso:
    def __init__(self):
        try: self.keys=read('vinculos')
        except OSError: self.keys=[]
        self.pend=''
        self.inicio=0

    def pendiente(self):
        if time.ticks_diff(time.ticks_ms(),self.inicio)>60000: self.pend=''
        return self.pend

    def confirmar(self):
        if self.pendiente():
            keys=(self.keys+[self.pend])[-6:]
            guardar('vinculos',keys)
            self.keys=keys
            self.pend=''
            print('Navegador vinculado')

    def solicitar(self,k):
        if not k: raise ValueError('Clave no válida')
        if self.pendiente() and self.pend!=k:
            raise ValueError('Hay otra vinculación pendiente. Espera un minuto.')
        self.pend=k
        self.inicio=time.ticks_ms()
