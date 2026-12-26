"""Loopback HTTPS fixture with an ephemeral private trust anchor."""

import time, json
import base64, http.server, os, ssl, subprocess, sys, tempfile, threading


class Provider(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path in ["/batch","/first","/second","/new"]:
            assert self.headers["User-Agent"].startswith("CyberNet")
            rows=[f"socks5://127.0.0.1:{32522+i}#Lab-{i+1:02}" for i in range(25)]
            if self.path in ["/second","/new"]:
                rows=[f"socks5://127.0.0.1:{32622+i}#Node-{i+1:02}" for i in range(15)]
            if self.path=="/batch":
                rows.extend([rows[0],"vless://bad@localhost:80","vless://53f39753-fab1-48b3-a182-a22a34e32b3c@localhost:443?security=reality&sni=localhost&pbk=invalid"])
            encoded=base64.encodebytes(("\r\n".join(rows)).encode())
            self.send_response(200)
            self.send_header("Subscription-Userinfo","upload=1200; download=3550; total=10000; expire=1900000000")
            self.send_header("Profile-Update-Interval","12")
            if self.path=="/first":
                self.send_header("Profile-Title","base64:"+base64.b64encode(b"Subscription 01").decode())
            if self.path=="/second":
                self.send_header("Profile-Title","Subscription 02")
            self.send_header("Content-Length",str(len(encoded)))
            self.end_headers()
            self.wfile.write(encoded)
            return
        if self.path=="/broken":
            self.send_error(500)
            return
        assert self.headers["User-Agent"] == "CyberNetLocalTest"
        valid = base64.b64encode(b"socks5://127.0.0.1:32533")
        if self.path == "/device":
            assert self.headers["X-HWID"] == "a"*32
            assert self.headers["X-Device-OS"] == "Linux"
            assert self.headers["X-Device-Model"] == "Desktop"
        else:
            assert self.headers.get("X-HWID") is None
        data = b"x" * 2097153 if self.path == "/oversize" else valid
        code = {"/device": 200, "/old": 404, "/full": 200, "/valid": 200, "/oversize": 200, "/redirect": 302, "/failure": 500}[
            self.path
        ]
        self.send_response(code)
        if self.path == "/old":
            self.send_header("x-HWID-not-supported","true")
        if self.path == "/full":
            self.send_header("X-HWID-Max-Devices-Reached","true")
        if code == 302:
            self.send_header("Location", "/valid")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        try:
            self.wfile.write(data)
        except (ConnectionResetError, BrokenPipeError, ssl.SSLError):
            pass

    def log_message(self, *a):
        pass


with tempfile.TemporaryDirectory() as tmp:
    cert, key = tmp + "/crt", tmp + "/key"
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-days",
            "1",
            "-newkey",
            "rsa:2048",
            "-nodes",
            "-keyout",
            key,
            "-out",
            cert,
            "-subj",
            "/CN=localhost",
            "-addext",
            "subjectAltName=IP:127.0.0.1",
        ],
        check=True,
        stderr=subprocess.DEVNULL,
    )
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    with http.server.HTTPServer(("127.0.0.1", 32531), Provider) as server:
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        env=dict(os.environ,CURL_CA_BUNDLE=cert,NO_PROXY="127.0.0.1")
        if sys.argv[1]=="--serve":
            print(cert,flush=True)
            server_thread=threading.Event()
            server_thread.wait()
        elif sys.argv[1]=="--batch":
            class Origin(http.server.BaseHTTPRequestHandler):
                def do_GET(self):
                    self.send_response(200)
                    self.end_headers()
                    self.wfile.write(b"CyberNet-25-ok")
            with http.server.HTTPServer(("127.0.0.1",32523), Origin) as origin:
                threading.Thread(target=origin.serve_forever,daemon=True).start()
                proc=subprocess.Popen(["sing-box","run","-c","stdin"],stdin=subprocess.PIPE,text=True)
                try:
                    cfg={"log":{"disabled":True},"inbounds":[{"type":"socks","listen":"127.0.0.1","listen_port":32522,"tag":"a"},{"type":"socks","listen":"127.0.0.1","listen_port":32622,"tag":"b"}],"outbounds":[{"type":"direct"}]}
                    proc.stdin.write(json.dumps(cfg))
                    proc.stdin.close()
                    time.sleep(.4)
                    assert proc.poll() is None
                    subprocess.run(["cargo","test","--locked","--test","subscriptions","--","--ignored","tls_refresh_restart_and_connect"],env=env,check=True,timeout=240)
                finally:
                    proc.terminate()
                    proc.wait()
                    origin.shutdown()
        else:
            subprocess.run([sys.argv[1]],env=env,check=True,timeout=20)
        server.shutdown()
    print("PASS HTTPS batch" if sys.argv[1]=="--batch" else "PASS HTTPS subscription / device opt-in / limit / 404 / custom User-Agent / size limit / redirect / HTTP error")
