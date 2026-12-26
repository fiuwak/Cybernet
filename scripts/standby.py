"""No Internet. The two HTTP CONNECT fixtures answer URLTest themselves."""
import json,os,subprocess,tempfile,time,socketserver,threading,http.client
class Proxy(socketserver.StreamRequestHandler):
    def handle(self):
        self.request.settimeout(4)
        if not self.server.online:
            return
        assert self.rfile.readline().startswith(b'CONNECT offline.test:80 ')
        while self.rfile.readline().strip():pass
        self.wfile.write(b'HTTP/1.1 200 Connection established\r\n\r\n')
        assert b'/check' in self.rfile.readline()
        time.sleep(.025)
        self.wfile.write(b'HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n')
class Local(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True
with tempfile.TemporaryDirectory() as tmp, Local(('127.0.0.1',39101),Proxy) as a, Local(('127.0.0.1',39102),Proxy) as b:
    path=tmp+'/pool.json'
    subprocess.run(['cargo','test','--offline','--test','standby','core','--','--ignored'],env=dict(os.environ,HN_POOL_FIXTURE=path),check=True)
    a.online=True;b.online=False
    for srv in (a,b):threading.Thread(target=srv.serve_forever,daemon=True).start()
    core=subprocess.Popen(['sing-box','run','-c',path])
    try:
        for i in [1,2,1]:
            a.online=i==1;b.online=i==2
            for _ in range(60):
                time.sleep(.1)
                probe=http.client.HTTPConnection('127.0.0.1',38991,timeout=1)
                ok=False
                try:
                    probe.set_tunnel("offline.test",80)
                    probe.request("GET","/check")
                    ok=probe.getresponse().status==204
                except (OSError,http.client.HTTPException):pass
                finally:probe.close()
                assert core.poll() is None
                con=http.client.HTTPConnection('127.0.0.1',38992,timeout=2)
                try:
                    con.request('GET','/proxies/vpn',headers={'Authorization':'Bearer local-test'})
                    current=json.load(con.getresponse())['now']
                    if ok and current==f'pool:{i}':break
                except ConnectionRefusedError:pass
                finally:con.close()
            else:raise AssertionError((current,i))
            print(current,flush=True)
            time.sleep(1.3)
    finally:
        core.terminate();core.wait()
        a.shutdown();b.shutdown()
