import time, gc, json
from machine import Pin
from avisos import aviso
from radio import online, request, refresh, quote

NAME='Echo Dot Salón'
URI='spotify:track:2ARuQCjfOMW878sfb6yYty'
token=None
def api(path='',body=None):
    global token
    for attempt in range(2):
        if not token: token=refresh()
        code,result=request('api.spotify.com','/v1/me/player'+path,'GET' if body is None else 'PUT',token,body or b'')
        if code==401:
            token=None
            continue
        if code not in (200,202,204): raise RuntimeError('Spotify',code)
        return result or {}
    raise RuntimeError('renovar acceso')

def destino():
    ds=[d for d in api('/devices')['devices'] if d.get('name')==NAME]
    if len(ds)!=1 or not ds[0].get('id') or ds[0].get('is_restricted',True):
        raise RuntimeError('Destino ausente, ambiguo o restringido')
    return ds[0]['id']

def estado(dest):
    s=api()
    same=(s.get('device') or {}).get('id')==dest and (s.get('item') or {}).get('uri')==URI
    return same, bool(s.get('is_playing')),s.get('progress_ms') or 0

def accion(mode='toggle'):
    online()
    dest=destino()
    same,playing,ms=estado(dest)
    if playing and not same:
        aviso('bloqueada')
        print('Otra reproducción activa, se respeta')
        return
    if mode=='pause' and not playing: return
    if mode=='resume' and playing: return True
    pause=playing and mode!='start'
    if pause:
        body=b''
    else:
        aviso('aceptada')
        body=json.dumps({'uris':[URI],'position_ms':ms if same and mode in ('toggle','resume') else 0}).encode()
    api(('/pause' if pause else '/play')+'?device_id='+quote(dest),body)
    print('Pausa enviada' if pause else 'Play enviado')
    for _ in range(3):
        time.sleep_ms(900)
        ok,active,pos=estado(dest)
        if ok and active!=pause:
            print('Confirmado',NAME,URI,active,pos)
            return active
    aviso('error')
    print('Sin confirmación, no se reintenta')

from biblioteca import cargar, limpiar, guardar, revision
from avisos import Cambio
import network
from localweb import Web
reader=None
last=''
learn=None
cambio=Cambio()
active_card=False
prev_scan=0
removed=None
bad=0

def info():
    data=cargar()
    return dict(data=data,rev=revision(data),reader=bool(reader),last=last)

def aprender():
    return learn is not None and time.ticks_diff(time.ticks_ms(),learn)<90000

def route(path,obj):
    global NAME,URI,learn,active_card
    if path=='/info': return info()
    if path=='/save':
        data=limpiar(obj['data'])
        if revision(cargar())!=obj['rev']: raise ValueError('Colección modificada. Recarga la página.')
        guardar('cards',data)
        NAME=data['echo']
        learn=None
        return info()
    if path=='/scan':
        if obj.get('start'): learn=time.ticks_ms()
        if obj.get('stop'): learn=None
        return dict(reader=bool(reader),uid=last,learning=aprender())
    if path=='/devices':
        return dict(devices=[d['name'] for d in api('/devices')['devices'] if d.get('id') and not d.get('is_restricted',True)])
    if path=='/current':
        s=api()
        item=s.get('item') or {}
        if item.get('type')!='track' or not item.get('id'):
            raise ValueError('Pon una canción en Spotify y vuelve a intentarlo.')
        return dict(id=item['id'],title=item['name'],artist=', '.join(a['name'] for a in item['artists']),playing=s.get('is_playing',False))
    if path=='/toggle':
        tracks=[c for c in cargar()['cards'] if c['id']==obj.get('id')]
        if not tracks: raise ValueError('Guarda la canción primero.')
        old=URI
        URI='spotify:track:'+tracks[0]['id']
        try:
            result=accion()
            if result is None: raise ValueError('Otra reproducción activa o Spotify sin confirmar.')
        except Exception:
            URI=old
            raise
        active_card=False
        return dict(playing=result)
    raise ValueError('Ruta desconocida')

def poll_nfc():
    global prev_scan,last,removed,active_card,URI,reader,bad
    now=time.ticks_ms()
    if not reader or time.ticks_diff(now,prev_scan)<190: return
    prev_scan=now
    try:
        uid=reader.scan()
        bad=0
    except Exception:
        bad+=1
        if bad>5:
            reader=None
            aviso('error')
        return
    if not uid:
        if last:
            last=''
            removed=now
            cambio.retirada()
        if active_card and removed is not None and time.ticks_diff(now,removed)>=2000:
            active_card=False
            accion('pause')
        return
    if uid==last: return
    last=uid
    if aprender(): return
    item=next((x for x in cargar()['cards'] if x['uid']==uid),None)
    pista=item['id'] if item else None
    if not cambio.presente(pista): return
    removed=None
    if active_card and cambio.pista==pista: return
    old=URI
    URI='spotify:track:'+pista
    try:
        active_card=accion('resume') is True
        if active_card: cambio.confirmada(pista)
        else: URI=old
    except Exception:
        URI=old
        raise

def run():
    global NAME,URI,reader
    network.hostname('tocadiscos')
    button=Pin(0,Pin.IN,Pin.PULL_UP)
    data=cargar()
    NAME=data['echo']
    if data['cards']: URI='spotify:track:'+data['cards'][0]['id']
    del data
    web=Web(route)
    try:
        from lector import Lector
        reader=Lector()
    except Exception as e: print('Sin lector',type(e).__name__)
    try: online()
    except Exception as e: print('Red',type(e).__name__)
    wifi=network.WLAN(network.STA_IF)
    print('Web',wifi.ifconfig()[0],'NFC',bool(reader))
    since=None
    check=time.ticks_ms()
    while True:
        try:
            web.paso()
            now=time.ticks_ms()
            if time.ticks_diff(now,check)>30000:
                check=now
                if not wifi.isconnected(): online()
            if not button.value():
                if since is None: since=now
                if time.ticks_diff(now,since)>=2000 and web.auth.pendiente():
                    web.auth.confirmar()
                    aviso('aceptada')
            elif since is not None:
                duration=time.ticks_diff(now,since)
                since=None
                if 50<=duration<1000 and not web.auth.pendiente(): accion()
            poll_nfc()
        except Exception as e:
            print('Evento',type(e).__name__)
            aviso('error')
            gc.collect()
            time.sleep_ms(100)
if __name__=='__main__': run()
