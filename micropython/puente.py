"""Prueba USB: decisión en ESP32, OAuth y transporte HTTPS en el Mac."""
import json, subprocess, sys, time
from urllib.parse import urlencode
from urllib.request import Request
from urllib.error import HTTPError
import prueba_echo as p

def elegir(devices, pista, port):
    fields = ('name','id','is_restricted')
    reduced = [{k:d.get(k) for k in fields} for d in devices]
    code = "import simulacion as main,json;print(json.dumps(main.orden(json.loads(%r),%r)))" % (json.dumps(reduced),pista)
    out = subprocess.check_output([sys.executable,'-m','mpremote','connect',port,'exec',code],timeout=18)
    result = json.loads(out.decode().strip().splitlines()[-1])
    if not result:
        raise SystemExit('ESP32 descartó el destino o la pista.')
    dest, body = result
    if dest != p.target(devices,'Echo Dot Salón') or json.loads(body) != {'uris':['spotify:track:'+pista]}:
        raise SystemExit('La petición de la placa no coincide.')
    return dest,body.encode()

def prueba(client, port, pista):
    token = p.login(client,True)
    def api(path='',body=None):
        return p.fetch(Request('https://api.spotify.com/v1/me/player'+path,
            headers={'Authorization':'Bearer '+token,'Content-Type':'application/json'},
            method='GET' if body is None else 'PUT',data=body))
    devices = api('/devices')['devices']
    dest,body = elegir(devices,pista,port)
    print('ESP32 seleccionó el Echo Dot Salón y generó la petición correcta.')
    if api().get('is_playing'):
        raise SystemExit('Ya suena algo. No se interrumpe.')
    suffix='?'+urlencode({'device_id':dest})
    def coincide(s):
        return (s.get('device') or {}).get('id')==dest and (s.get('item') or {}).get('uri')=='spotify:track:'+pista
    api('/play'+suffix,body)
    print('Play aceptado')
    try:
        for i in range(6):
            time.sleep(1.5)
            s=api()
            if coincide(s) and s.get('is_playing'):
                print('Confirmado:',s['device']['name'],s['item']['name'],s['progress_ms'])
                time.sleep(7)
                break
        else:
            print('Sin confirmación de pista.')
    finally:
        s=api()
        if coincide(s) and s.get('is_playing'):
            print('Posición en ms:',s['progress_ms'])
            api('/pause'+suffix,b'')
            time.sleep(1.5)
            s=api()
            print('Pausa confirmada' if coincide(s) and s.get('is_playing') is False else 'Pausa enviada, estado no confirmado')
        else:
            print('No hay coincidencia activa para pausar.',(s.get('device') or {}).get('name'),(s.get('item') or {}).get('name'))
if __name__=='__main__':
    try: prueba(*sys.argv[1:])
    except HTTPError as e:
        print(e.code,e.read()[:180])
        sys.exit(1)
