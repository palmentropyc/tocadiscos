import subprocess,tempfile,sys,json
from prueba_echo import login

def copy(name,data):
    with tempfile.NamedTemporaryFile() as f:
        f.write(json.dumps(data).encode())
        f.flush()
        subprocess.run([sys.executable,'-m','mpremote','connect',sys.argv[1],'fs','cp',f.name,':'+name],stdout=subprocess.DEVNULL,check=True)
if sys.argv[2]=='manual':
    import tkinter as tk
    from tkinter import simpledialog
    root=tk.Tk()
    root.withdraw()
    root.attributes('-topmost',True)
    ssid=sys.argv[3]
    password=simpledialog.askstring('Tocadiscos ESP32','Clave wifi de '+ssid+' para guardar en la placa',show='*',parent=root)
    root.destroy()
    if not password: raise SystemExit('Cancelado')
    copy('wifi.json',[ssid,password])
elif sys.argv[2]=='wifi':
    ssid=sys.argv[3]
    password=subprocess.check_output(['security','find-generic-password','-D','AirPort network password','-a',ssid,'-w']).decode().rstrip('\n')
    if not password: raise SystemExit('Sin clave')
    copy('wifi.json',[ssid,password])
elif sys.argv[2]=='spotify':
    client=sys.argv[3]
    data=login(client,True,True)
    copy('auth.json',[client,data['refresh_token']])
else:
    raise SystemExit('Modo desconocido')
print('Configuración transferida por USB.')
