"""Linux integration fixture. Trust the ephemeral certificate only in this test process."""
import os, socket, ssl, subprocess, tempfile, time
from pathlib import Path

def read(stream, n):
    data = stream.recv(n, socket.MSG_WAITALL)
    assert len(data) == n
    return data

with tempfile.TemporaryDirectory() as tmp, socket.socket() as listener:
    cert, key = [str(Path(tmp)/file) for file in ("cert.pem","key.pem")]
    subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                    "-subj","/CN=api64.ipify.org","-addext","subjectAltName=DNS:api64.ipify.org,DNS:checkip.amazonaws.com",
                    "-keyout",key,"-out",cert],check=True,stderr=subprocess.DEVNULL)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert,key)
    bad_cert,bad_key=str(Path(tmp)/"bad.pem"),str(Path(tmp)/"bad.key")
    subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                    "-subj","/CN=api64.ipify.org","-keyout",bad_key,"-out",bad_cert],
                    check=True,stderr=subprocess.DEVNULL)
    untrusted=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    untrusted.load_cert_chain(bad_cert,bad_key)
    listener.bind(("127.0.0.1",0))
    listener.listen()
    listener.settimeout(1)
    proc=subprocess.Popen(["cargo","test","--offline","--test","ip_check","ip_failover","--","--ignored","--nocapture"],
        env=dict(os.environ,NO_PROXY="*",no_proxy="*",CURL_CA_BUNDLE=cert,HN_TEST_PORT=str(listener.getsockname()[1])))
    primary,backup=b"api64.ipify.org",b"checkip.amazonaws.com"
    for host,status,body in [(primary,403,b"Denied"),(backup,200,b"192.0.2.15\n"),
                             (primary,200,b"2001:db8::8"),(primary,503,b""),(backup,200,b"not an IP"),
                             (primary,"alert",b""),(primary,200,b"192.0.2.27"),
                             (primary,"bad",b""),(backup,403,b"Denied")]:
        while proc.poll() is None:
            try:
                conn,_=listener.accept()
                break
            except socket.timeout:
                continue
        else:
            raise SystemExit(proc.returncode or 1)
        with conn:
            conn.settimeout(5)
            if status is None:
                continue
            assert read(conn,1)==b'\x05'
            read(conn,read(conn,1)[0])
            conn.sendall(b'\x05\x00')
            assert read(conn,4)==b'\x05\x01\x00\x03'
            assert read(conn,read(conn,1)[0])==host
            assert read(conn,2)==b'\x01\xbb'
            conn.sendall(bytes.fromhex('050000017f00000101bb'))
            if status=="alert":
                conn.recv(4096)
                conn.sendall(bytes.fromhex("15030300020246"))
                continue
            if status=="bad":
                try:
                    untrusted.wrap_socket(conn,server_side=True)
                except ssl.SSLError:
                    continue
                raise AssertionError("untrusted TLS accepted")
            with tls.wrap_socket(conn,server_side=True) as channel:
                if body==b"192.0.2.27":
                    assert channel.version()=="TLSv1.2"
                assert channel.recv(4096).startswith(b'GET / ')
                channel.sendall(f'HTTP/1.1 {status} Test\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n'.encode()+body)
    raise SystemExit(proc.wait(timeout=20))
