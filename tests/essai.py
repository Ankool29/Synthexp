# Essai sur émulateur : ouvre l'app, scanne un son, exporte un keygroup, vérifie les fichiers et le micro.
import json,subprocess,time,urllib.request,sys,websocket
A=lambda *a:subprocess.run(['adb',*a],capture_output=True,text=True).stdout
PK='com.ankool29.formeetmatiere'
A('install','-r','forme-et-matiere.apk');A('shell','pm','grant',PK,'android.permission.RECORD_AUDIO');A('logcat','-c');A('shell','am','start','-n',PK+'/.MainActivity');time.sleep(12)
pid=A('shell','pidof',PK).strip();print('pid',pid);A('forward','tcp:9222','localabstract:webview_devtools_remote_'+pid)
for _ in range(20):
    try: u=json.load(urllib.request.urlopen('http://127.0.0.1:9222/json'))[0]['webSocketDebuggerUrl'];break
    except Exception as e: print(e);time.sleep(3)
w=websocket.create_connection(u,timeout=240,suppress_origin=True);n=0
def js(x):
    global n;n+=1;w.send(json.dumps({'id':n,'method':'Runtime.evaluate','params':{'expression':x,'awaitPromise':True,'returnByValue':True,'userGesture':True}}))
    while True:
        r=json.loads(w.recv())
        if r.get('id')==n:
            r=r['result']
            if 'exceptionDetails' in r: print(r);sys.exit(1)
            return r['result'].get('value')
att="const $=i=>document.getElementById(i),d=ms=>new Promise(r=>setTimeout(r,ms)),att=async(f,s)=>{for(let i=0;i<s*4;i++){if(f())return true;await d(250)}return false};"
def ok(nom,v):
    print(nom,':',v,flush=True)
    if not v: A('shell','screencap','-p','/sdcard/e.png');A('pull','/sdcard/e.png','ecran-erreur.png');print(A('logcat','-d')[-3000:]);sys.exit(1)
ok('prêt',js("(async()=>{%s return await att(()=>/Hz/.test($('rf').textContent),120)&&$('read').innerText})()"%att))
ok('polices',js("document.fonts.ready.then(()=>[...document.fonts].filter(f=>f.status==='loaded').length)"))
A('shell','screencap','-p','/sdcard/e.png');A('pull','/sdcard/e.png','ecran-1.png')
ok('micro',js("navigator.mediaDevices.getUserMedia({audio:true}).then(s=>{const t=s.getTracks().length;s.getTracks().forEach(x=>x.stop());return t})"))
ok('volume',js("(async()=>{%s document.querySelector('#vol [data-v=bombe]').click();await d(1500);return await att(()=>/tourner/.test($('msg').textContent),120)&&!$('gl').hidden})()"%att));time.sleep(3)
A('shell','screencap','-p','/sdcard/e.png');A('pull','/sdcard/e.png','ecran-2.png')
ok('billes',js("(async()=>{%s document.querySelector('#tto [data-v=billes]').click();return await att(()=>/Touche/.test($('msg').textContent),90)&&!$('tbody').hidden})()"%att))
for t in ['matiere','reglages','geste','contact','mutation','clavier','forme']:
    ok('onglet '+t,js("(async()=>{%s document.querySelector('#tabs [data-t=%s]').click();await d(300);const p=$('panel'),v=document.querySelectorAll('.pg[data-t]:not([hidden])');return v.length===1&&v[0].scrollHeight<=p.clientHeight&&document.scrollingElement.scrollHeight<=innerHeight+1})()"%(att,t)))
    A('shell','screencap','-p','/sdcard/e.png');A('pull','/sdcard/e.png','ecran-'+t+'.png')
js("document.getElementById('xo').click()");time.sleep(1);A('shell','screencap','-p','/sdcard/e.png');A('pull','/sdcard/e.png','ecran-export.png')
A('shell','input','keyevent','4');time.sleep(2);ok('retour ferme la fenêtre',js("!document.querySelector('dialog[open]')&&document.visibilityState==='visible'"))
ok('export',js("(async()=>{%s $('sec').value='2';$('step').value='12';$('go').click();await att(()=>/enregistré,|échoué/.test($('est').textContent),180);return /enregistré,/.test($('est').textContent)&&$('est').textContent})()"%att))
f=A('shell','find','/sdcard/Download','-type','f');print(f);ok('fichiers','.xpm' in f and f.count('.WAV')==10)
ok('wav',js("(async()=>{%s await d(500);$('one').click();return await att(()=>/\\.wav enregistré/.test($('est').textContent),60)&&$('est').textContent})()"%att))
ok('sans plantage','FATAL EXCEPTION' not in A('logcat','-d'))
