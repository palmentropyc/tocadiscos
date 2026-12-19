import biblioteca as b
from main import info
d=info()
assert d['data']==b.limpiar(d['data'])
print('Fichas',len(d['data']['cards']),'Navegadores',len(b.Acceso().keys))
c=dict(title='Demo',artist='',uid='0123456789ABCD',id='A'*22)
assert b.limpiar(dict(echo='x',cards=[c]))['cards'][0]==c
for cards in ([c,c],[dict(c,id='bad')],[dict(c,uid='1234')],[dict(c,title='')],[c]*61):
    try: b.limpiar(dict(echo='x',cards=cards))
    except ValueError: continue
    raise AssertionError
print('Validación OK')
