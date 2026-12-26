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
                    "-subj","/CN=www.gstatic.com","-addext","subjectAltName=DNS:www.gstatic.com",
                    "-keyout",key,"-out",cert],check=True,stderr=subprocess.DEVNULL)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert,key)
    listener.bind(("127.0.0.1",0))
    listener.listen()
    listener.settimeout(1)
    proc=subprocess.Popen(["cargo","test","--offline","--test","latency","handshake","--","--ignored","--nocapture"],
        env=dict(os.environ,CURL_CA_BUNDLE=cert,HN_TEST_PORT=str(listener.getsockname()[1])))
    for status in (204,403,None):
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
            time.sleep(.25)
            conn.sendall(b'\x05\x00')
            assert read(conn,4)==b'\x05\x01\x00\x03'
            assert read(conn,read(conn,1)[0])==b'www.gstatic.com'
            assert read(conn,2)==b'\x01\xbb'
            conn.sendall(bytes.fromhex('050000017f00000101bb'))
            with tls.wrap_socket(conn,server_side=True) as channel:
                assert channel.recv(4096).startswith(b'GET /generate_204 ')
                channel.sendall(f'HTTP/1.1 {status} Test\r\nContent-Length: 0\r\nConnection: close\r\n\r\n'.encode())
    raise SystemExit(proc.wait(timeout=20))
