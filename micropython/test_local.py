import main as m
m.online=lambda:None
log=[]
playing=False
def fake(path='',body=None):
    global playing
    if path=='/devices':
        return {'devices':[dict(name=m.NAME,id='test',is_restricted=False)]}
    if not path:
        return {'device':{'id':'test'},'item':{'uri':m.URI},'is_playing':playing,'progress_ms':101}
    log.append(path)
    playing=path.startswith('/play?')
    if playing: assert m.URI.encode() in body
m.api=fake
m.accion()
m.accion()
assert log==['/play?device_id=test','/pause?device_id=test']
m.estado=lambda dest:(False,True,0)
m.accion()
assert len(log)==2
print('Botón simulado OK')
