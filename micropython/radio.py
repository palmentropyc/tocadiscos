import os, time, gc, network, ntptime, socket, ssl, json

def read(name):
    with open(name+'.json') as f:
        return json.load(f)

def online():
    w=network.WLAN(network.STA_IF)
    w.active(True)
    if not w.isconnected():
        w.connect(*read('wifi'))
        for _ in range(60):
            if w.isconnected(): break
            time.sleep_ms(250)
        if not w.isconnected(): raise RuntimeError('wifi',w.status())
    if time.gmtime()[0]<2026:
        for host in ('time.cloudflare.com','pool.ntp.org','time.google.com'):
            try:
                ntptime.host=host
                ntptime.settime()
                break
            except OSError: pass
        if time.gmtime()[0]<2026: raise RuntimeError('reloj')
    gc.collect()

def request(host,path,method='GET',token=None,data=b''):
    gc.collect()
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.verify_mode=ssl.CERT_REQUIRED
    ctx.load_verify_locations(cafile='roots.pem')
    s=socket.socket()
    try:
        s.settimeout(10)
        s.connect(socket.getaddrinfo(host,443)[0][-1])
        s=ctx.wrap_socket(s,server_hostname=host)
        req=method+' '+path+' HTTP/1.1\r\nHost: '+host+'\r\nConnection: close\r\n'
        if token: req+='Authorization: Bearer '+token+'\r\n'
        if method!='GET':
            kind='application/json' if token else 'application/x-www-form-urlencoded'
            req+='Content-Type: '+kind+'\r\nContent-Length: '+str(len(data))+'\r\n'
        s.write((req+'\r\n').encode()+data)
        status=int(s.readline().split()[1])
        chunk=False
        length=None
        while True:
            line=s.readline().strip().lower()
            if not line: break
            if line.startswith(b'content-length:'): length=int(line.split(b':')[1])
            if b'chunked' in line: chunk=True
        if status not in (200,204) or method=='PUT' or status==204:
            return status,None
        if chunk:
            raw=bytearray()
            while True:
                n=int(s.readline().strip().split(b';')[0],16)
                if not n: break
                raw.extend(s.read(n))
                s.readline()
        else:
            raw=s.read(length) if length is not None else s.read()
    finally:
        s.close()
    del ctx,s,req
    gc.collect()
    return status,json.loads(raw) if raw else None

def quote(v):
    return ''.join(chr(i) if (48<=i<=57 or 65<=i<=90 or 97<=i<=122) else '%%%02X'%i for i in v.encode())

def refresh():
    client,key=read('auth')
    data='grant_type=refresh_token&client_id='+quote(client)+'&refresh_token='+quote(key)
    code,obj=request('accounts.spotify.com','/api/token','POST',data=data.encode())
    if code!=200: raise RuntimeError('OAuth',code)
    if obj.get('refresh_token') and obj['refresh_token']!=key:
        with open('auth.new','w') as f: json.dump([client,obj['refresh_token']],f)
        os.rename('auth.new','auth.json')
    return obj['access_token']
