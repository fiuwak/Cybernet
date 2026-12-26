"""Loopback fixture for the DNS status values used by the desktop IP check."""
import json, socket, subprocess, time, secrets
with socket.socket() as sock:
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]
key = secrets.token_hex(24)
for denied in (False, True):
    rules = [dict(domain="www.microsoft.com", action="reject")] if denied else [dict(query_type="A",server="fake")]
    config = dict(route=dict(default_domain_resolver="unused"),dns=dict(servers=[dict(type="udp",tag="unused",server="127.0.0.1",server_port=39991),dict(type="fakeip", tag="fake", inet4_range="198.18.0.0/15")], rules=rules, final="unused"),
                  experimental=dict(clash_api=dict(external_controller=f"127.0.0.1:{port}", secret=key)))
    core = subprocess.Popen(["sing-box","run","-c","stdin"], stdin=subprocess.PIPE)
    try:
        core.stdin.write(json.dumps(config).encode())
        core.stdin.close()
        for attempt in range(50):
            try:
                conn = socket.create_connection(("127.0.0.1",port),timeout=2)
                break
            except ConnectionRefusedError:
                time.sleep(.05)
        else:
            raise RuntimeError("local API unavailable")
        with conn:
            conn.sendall(f"GET /dns/query?name=www.microsoft.com&type=A HTTP/1.0\r\nHost: 127.0.0.1:{port}\r\nAuthorization: Bearer {key}\r\nConnection: close\r\n\r\n".encode())
            reply=json.loads(conn.makefile("rb").read().split(b"\r\n\r\n")[1])
            ok = reply.get("Status")==0 and bool(reply.get("Answer"))
            assert ok != denied,reply
            print("Denied",denied,"DNS response valid",ok)
    finally:
        core.terminate()
        core.wait()
