"""Ephemeral loopback server and certificate. No external traffic."""
import json, tempfile, subprocess, threading, time, os, http.server
from pathlib import Path
class Target(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'cybernet-test')
with tempfile.TemporaryDirectory() as tmp, http.server.HTTPServer(('127.0.0.1',39885),Target) as httpd:
    threading.Thread(target=httpd.serve_forever,daemon=True).start()
    cert,key=[str(Path(tmp)/x) for x in ('cert.pem','key.pem')]
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost','-keyout',key,'-out',cert],check=True,stderr=subprocess.DEVNULL)
    errors=[]
    for proto,transport in [('socks4',''),('anytls',''),('trojan','httpupgrade'),('trojan','http')]:
        inbound=dict(type=proto,listen='127.0.0.1',listen_port=39883)
        uri=proto+'://127.0.0.1:39883'
        if proto=='socks4':
            inbound['type']='socks'
        else:
            inbound.update(users=[dict(name='test',password='test')],tls=dict(enabled=True,certificate_path=cert,key_path=key))
            uri=proto+'://test@127.0.0.1:39883?sni=localhost'
        if transport:
            inbound['transport']=dict(type=transport,path='/probe')
            uri+='&type='+transport+'&path=%2Fprobe'
        print(proto,transport,flush=True)
        core=subprocess.Popen(['sing-box','run','-c','stdin'],stdin=subprocess.PIPE)
        try:
            core.stdin.write(json.dumps(dict(inbounds=[inbound],outbounds=[dict(type='direct')])).encode())
            core.stdin.close()
            time.sleep(.35)
            if core.poll()!=None or subprocess.run(['cargo','test','--offline','--test','transports','--','--ignored'],env=dict(os.environ,SSL_CERT_FILE=cert,HN_URI=uri)).returncode:
                errors.append((proto,transport))
        finally:
            core.terminate()
            core.wait()
    assert not errors,errors
