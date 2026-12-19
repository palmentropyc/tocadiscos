"""Prueba de Spotify Connect desde el Mac. Sin dependencias ni tokens en disco."""
import argparse, base64, hashlib, json, re, secrets, time, webbrowser
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlencode, urlsplit
from urllib.request import Request, urlopen
from urllib.error import HTTPError, URLError

REDIRECT = 'http://127.0.0.1:8989/login'
def fetch(req):
    with urlopen(req, timeout=12) as res:
        data = res.read()
        if req.get_method() == "PUT":
            return {}  # El estado se verifica por GET. Algunas respuestas no son JSON.
        return json.loads(data) if data else {}

def login(client, play, persist=False):
    state = secrets.token_urlsafe(24)
    verifier = secrets.token_urlsafe(48)
    challenge = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).decode().rstrip('=')
    scope = 'user-read-playback-state' + (' user-modify-playback-state' if play else '')
    class Callback(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass
        def do_GET(self):
            url = urlsplit(self.path)
            q = parse_qs(url.query)
            if url.path != '/login' or q.get('state') != [state]:
                self.send_error(400)
                return
            self.server.result = q.get('code', [''])[0]
            self.send_response(200)
            self.send_header('Content-Type','text/plain')
            self.end_headers()
            self.wfile.write(b'Vuelve a la terminal. Puedes cerrar esta ventana.')
    with HTTPServer(('127.0.0.1',8989),Callback) as srv:
        srv.timeout = 1
        deadline = time.monotonic()+150
        webbrowser.open('https://accounts.spotify.com/authorize?'+urlencode(dict(
            client_id=client, response_type='code', redirect_uri=REDIRECT, scope=scope,
            state=state, code_challenge_method='S256', code_challenge=challenge)))
        while not hasattr(srv,'result') and time.monotonic()<deadline:
            srv.handle_request()
        if not getattr(srv,'result',None):
            raise SystemExit('Autorización cancelada o caducada.')
    result = fetch(Request('https://accounts.spotify.com/api/token', data=urlencode(dict(
        grant_type='authorization_code', client_id=client, code=srv.result,
        redirect_uri=REDIRECT, code_verifier=verifier)).encode()))
    return result if persist else result['access_token']

def target(devices, name):
    hits = [d for d in devices if d.get('name') == name]
    if len(hits)!=1 or not hits[0].get('id') or hits[0].get('is_restricted',True):
        raise SystemExit('Destino ausente, ambiguo o restringido. No se envió música.')
    return hits[0]['id']

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('client_id',help='Client ID público de la aplicación')
    parser.add_argument('--echo', help='Nombre exacto del dispositivo')
    parser.add_argument('--pista', help='ID de canción de Spotify de 22 caracteres')
    args = parser.parse_args()
    if bool(args.echo)!=bool(args.pista) or (args.pista and not re.fullmatch('[a-zA-Z0-9]{22}',args.pista)):
        parser.error('Indica juntos --echo y --pista con un ID válido, o ninguno para consultar.')
    token = login(args.client_id, bool(args.pista))
    def api(path, body=None):
        return fetch(Request('https://api.spotify.com/v1/me/player'+path,
            headers={'Authorization':'Bearer '+token,'Content-Type':'application/json'},
            method='GET' if body is None else 'PUT',
            data=None if body is None else json.dumps(body).encode()))
    devices = api('/devices')['devices']
    if not devices:
        print('Spotify no devuelve dispositivos.')
    for d in devices:
        print(d['name'], 'activo' if d['is_active'] else 'inactivo',
              'restringido' if d['is_restricted'] else '')
    if not args.pista:
        return
    dest = target(devices,args.echo)
    if any(d.get('is_active') for d in devices) and api('').get('is_playing'):
        raise SystemExit('Hay una reproducción en curso. No se interrumpe.')
    uri='spotify:track:'+args.pista
    api('/play?'+urlencode({'device_id':dest}),{'uris':[uri]})
    for wait in (1,2,4):
        time.sleep(wait)
        status=api('')
        if (status.get('is_playing') and (status.get('item') or {}).get('uri')==uri
                and (status.get('device') or {}).get('id')==dest):
            print('Spotify confirma pista y dispositivo. Comprueba el sonido y el final.')
            return
    raise SystemExit('Solicitud aceptada sin confirmación de pista y destino. No se reintenta.')

if __name__=='__main__':
    try:
        main()
    except HTTPError as e:
        raise SystemExit(f'Spotify respondió HTTP {e.code}. Revisa la autorización y el destino.')
    except URLError:
        raise SystemExit('No se pudo conectar con Spotify.')
