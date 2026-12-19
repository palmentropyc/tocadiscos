import gc, socket, select, network, json, time
from biblioteca import Acceso, huella

def enviar(s,code,data=None):
    if data is None:
        typ='text/html; charset=utf-8'
        body=None
    else:
        typ='application/json'
        body=json.dumps(data).encode()
    s.write(('HTTP/1.0 %d %s\r\nContent-Type: %s\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src \'none\'; connect-src \'self\'; style-src \'unsafe-inline\'; script-src \'unsafe-inline\'; img-src data: blob:; frame-ancestors \'none\'\r\n\r\n'%(code,'OK' if code==200 else 'Error',typ)).encode())
    if body is not None: s.write(body)
    else:
        with open('index.html','rb') as f:
            while True:
                chunk=f.read(2048)
                if not chunk: break
                s.write(chunk)

class Web:
    def __init__(self,route):
        self.route=route
        self.auth=Acceso()
        s=socket.socket()
        s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        s.bind(('0.0.0.0',80))
        s.listen(4)
        self.s=s
        self.poll=select.poll()
        self.poll.register(s,select.POLLIN)
        self.clients=[]

    def paso(self):
        for sock,evt in self.poll.ipoll(20):
            if sock is self.s:
                c,_=sock.accept()
                if len(self.clients)>=4: c.close()
                else:
                    self.clients.append((c,time.ticks_ms()))
                    self.poll.register(c,select.POLLIN)
            else:
                self.cerrar(sock,True)
                break
        for c,ts in self.clients:
            if time.ticks_diff(time.ticks_ms(),ts)>15000:
                self.cerrar(c,False)
                break

    def cerrar(self,s,procesar):
        self.poll.unregister(s)
        self.clients=[par for par in self.clients if par[0] is not s]
        try:
            if procesar:
                s.settimeout(3)
                self.handle(s)
        except Exception as e:
            print('HTTP',type(e).__name__)
        finally:
            s.close()
            gc.collect()

    def handle(self,s):
        buf=b''
        while b'\r\n\r\n' not in buf:
            chunk=s.recv(1024)
            if not chunk or len(buf)>4096: return
            buf+=chunk
        head,body=buf.split(b'\r\n\r\n',1)
        lines=head.decode().split('\r\n')
        method,path,_=lines[0].split()
        h={}
        for line in lines[1:]:
            a,b=line.split(':',1)
            h[a.lower()]=b.strip()
        host=h.get('host','').lower()
        if host.split(':')[0] not in ('tocadiscos.local',network.WLAN(network.STA_IF).ifconfig()[0]):
            return enviar(s,403,{'error':'Host no permitido'})
        if method=='GET' and path=='/': return enviar(s,200)
        if method!='POST' or h.get('origin','http://'+host)!='http://'+host or h.get('content-type')!='application/json':
            return enviar(s,404,{})
        k=huella(h.get('x-mando',''))
        if not k: return enviar(s,403,{'error':'Falta vinculación'})
        try:
            if path=='/pair':
                if k not in self.auth.keys: self.auth.solicitar(k)
                return enviar(s,200,{'ok':k in self.auth.keys})
            if path=='/status':
                return enviar(s,200,{'ok':k in self.auth.keys})
            if k not in self.auth.keys: return enviar(s,403,{'error':'Vuelve a vincular el navegador'})
            size=int(h.get('content-length','0'))
            if not 0<size<=18000: return enviar(s,413,{'error':'El archivo supera 18 kB'})
            if len(body)<size: body+=s.read(size-len(body))
            if len(body)!=size: return
            obj=json.loads(body)
            del head,lines,h,buf,body
            gc.collect()
            if path=='/forget':
                from biblioteca import guardar
                guardar('vinculos',[])
                self.auth.keys=[]
                self.auth.pend=''
                return enviar(s,200,{})
            data=self.route(path,obj)
        except ValueError as e: return enviar(s,400,{'error':str(e)[:140]})
        except Exception as e:
            print('Ruta',path,type(e).__name__)
            return enviar(s,503,{'error':'No se pudo completar. Comprueba el wifi y Spotify.'})
        enviar(s,200,data)
