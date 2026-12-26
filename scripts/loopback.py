"""Offline-only protocol interop. Requires openssl, curl, sing-box, and the loopback example."""

import json, tempfile, subprocess as sp, socket, time, threading, os, sys, http.server, base64
from pathlib import Path

client = sys.argv[1] if len(sys.argv) > 1 else "target/debug/examples/loopback"
uid = "53f39753-fab1-48b3-a182-a22a34e32b3c"
host = "127.0.0.1"
data = os.urandom(65536)


class Origin(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass


server = http.server.HTTPServer((host, 32523), Origin)
threading.Thread(target=server.serve_forever, daemon=True).start()


def pair(name):
    return [
        line.split(": ")[1]
        for line in sp.check_output(
            ["sing-box", "generate", name + "-keypair"], text=True
        ).splitlines()
    ]


def run():
    failures = []
    with tempfile.TemporaryDirectory() as d:
        cert = d + "/crt"
        key = d + "/key"
        sp.run(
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
                "subjectAltName=IP:127.0.0.1,DNS:localhost",
            ],
            stderr=sp.DEVNULL,
            check=True,
        )
        tls = sp.Popen(
            [
                "openssl",
                "s_server",
                "-tls1_3",
                "-groups",
                "X25519",
                "-alpn",
                "h2,http/1.1",
                "-quiet",
                "-www",
                "-accept",
                "127.0.0.1:32527",
                "-cert",
                cert,
                "-key",
                key,
            ],
            stdout=sp.DEVNULL,
            stderr=sp.DEVNULL,
        )
        for kind in [
            "socks5",
            "http",
            "https",
            "https-untrusted",
            "shadowsocks",
            "ss2022",
            "vless",
            "vmess",
            "vless-ws",
            "vless-grpc",
            "trojan",
            "hysteria2",
            "tuic",
            "wireguard",
            "vless-reality",
        ]:
            proto = {"socks5": "socks", "ss2022": "shadowsocks", "https": "http"}.get(
                kind.split("-")[0], kind.split("-")[0]
            )
            i = dict(type=proto, listen=host, listen_port=32522)
            user = {}
            p = dict(type=kind.split("-")[0], server=host, port=32522)
            if proto in ["vless", "vmess", "tuic"]:
                user["uuid"] = p["uuid"] = uid
            if proto in ["trojan", "hysteria2", "tuic"]:
                user["password"] = p["password"] = "local-only"
            if user:
                i["users"] = [user]
            if proto == "shadowsocks":
                p["type"] = proto
                i["method"] = p["cipher"] = (
                    "aes-128-gcm" if kind != "ss2022" else "2022-blake3-aes-128-gcm"
                )
                i["password"] = p["password"] = base64.b64encode(
                    os.urandom(16)
                ).decode()
            if kind in [
                "https",
                "https-untrusted",
                "trojan",
                "hysteria2",
                "tuic",
                "vless-ws",
                "vless-grpc",
            ]:
                i["tls"] = dict(enabled=True, certificate_path=cert, key_path=key)
                p.update(tls=True, sni="localhost")
            if kind in ("vless-ws", "vless-grpc"):
                i["transport"] = dict(type=kind[6:])
                p["transport"] = kind[6:]
                if kind == "vless-ws":
                    i["transport"]["path"] = p["path"] = "/test"
                else:
                    i["transport"]["service_name"] = p["path"] = "test"
            if kind == "vless-reality":
                private, public = pair("reality")
                i["tls"] = dict(
                    enabled=True,
                    server_name="localhost",
                    reality=dict(
                        enabled=True,
                        handshake=dict(server=host, server_port=32527),
                        private_key=private,
                        short_id=["aa01"],
                    ),
                )
                p.update(
                    tls=True,
                    sni="localhost",
                    public_key=public,
                    short_id="aa01",
                    fingerprint="chrome",
                )
            cfg = dict(inbounds=[i], outbounds=[dict(type="direct")])
            target = host
            if kind == "wireguard":
                a, b = pair("wg")
                c, e = pair("wg")
                target = "10.55.55.1"
                cfg = dict(
                    endpoints=[
                        dict(
                            type="wireguard",
                            tag="wg-in",
                            address=["10.55.55.1/32"],
                            listen_port=32522,
                            private_key=a,
                            peers=[dict(public_key=e, allowed_ips=["10.55.55.2/32"])],
                        )
                    ],
                    outbounds=[dict(type="direct", tag="direct")],
                    route=dict(
                        rules=[
                            dict(
                                action="route", override_address=host, outbound="direct"
                            )
                        ],
                        final="direct",
                    ),
                )
                p.update(
                    addresses=["10.55.55.2/32"],
                    password=c,
                    public_key=b,
                    allowed=["0.0.0.0/0"],
                )
            cfg["log"] = {"disabled": True}
            proc = sp.Popen(
                ["sing-box", "run", "-c", "stdin"], stdin=-1, stderr=-1, text=True
            )
            c = None
            try:
                proc.stdin.write(json.dumps(cfg))
                proc.stdin.close()
                time.sleep(0.25)
                if proc.poll() != None:
                    raise ValueError(proc.stderr.read()[-300:])
                env = os.environ.copy()
                if kind != "https-untrusted":
                    env["SSL_CERT_FILE"] = cert
                c = sp.Popen([client], stdin=-1, stdout=-1, text=True, env=env)
                c.stdin.write(json.dumps(p) + "\n")
                c.stdin.flush()
                if c.stdout.readline().strip() != "ready":
                    raise ValueError("client startup")
                for proxy in ["socks5h", "http"]:
                    r = sp.run(
                        [
                            "curl",
                            "-q",
                            "-fs",
                            "--max-time",
                            "5",
                            "--noproxy",
                            "",
                            "-x",
                            proxy + "://127.0.0.1:32521",
                            f"http://{target}:32523/",
                        ],
                        stdout=-1,
                    )
                    if kind == "https-untrusted":
                        assert r.returncode != 0 and r.stdout != data
                    else:
                        assert r.returncode == 0 and r.stdout == data, (
                            proxy,
                            r.returncode,
                            len(r.stdout),
                        )
                c.stdin.write("\n")
                c.stdin.flush()
                metrics = json.loads(c.stdout.readline())
                if kind != "https-untrusted":
                    assert metrics["down"] >= len(data) * 2
                print("PASS", kind, metrics["down"], flush=True)
            except Exception as e:
                failures.append(kind)
                print("FAIL", kind, str(e), flush=True)
            finally:
                if c:
                    c.stdin.close()
                    c.wait(timeout=6)
                proc.terminate()
                proc.wait()
        tls.terminate()
        tls.wait()
    if failures:
        raise SystemExit(str(failures))


if __name__ == "__main__":
    run()
