"""Run inside a fresh 1440x1000 Xvfb without a window manager. No Internet traffic."""

import sys, os, time, tempfile, subprocess as sp, threading, psutil, socket, http.server, json

cmd = sys.argv[1]
duration = int(sys.argv[2]) if len(sys.argv) > 2 else 30


def xd(*args):
    return sp.run(
        ["xdotool", *map(str, args)], stdout=-1, stderr=-1, text=True
    ).stdout.strip()


def windows(pid):
    return xd("search", "--onlyvisible", "--pid", pid, "--name", "CyberNet").splitlines()


def click(win, x, y):
    xd("mousemove", "--window", win, x, y, "click", 1)


def wait(cond, timeout=10):
    t = time.monotonic()
    while not cond():
        if time.monotonic() - t > timeout:
            raise TimeoutError(str(cond))
        time.sleep(0.05)


def port():
    try:
        with socket.create_connection(("127.0.0.1", 2080), 0.5) as conn:
            conn.sendall(bytes([5,1,0]))
            return conn.recv(2)==bytes([5,0])
    except OSError:
        return False


def report(p, sec):
    procs = [p, *p.children(recursive=True)]
    for proc in procs:
        proc.cpu_percent()
    time.sleep(sec)
    output = [
        (
            proc.name(),
            round(proc.memory_info().rss / 2**20, 2),
            round(proc.memory_full_info().pss / 2**20, 2),
            proc.cpu_percent(),
        )
        for proc in procs
    ]
    print("RSS MiB, PSS MiB, CPU %", output, flush=True)


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"CyberNet-loopback")

    def log_message(self, *args):
        pass


server = http.server.HTTPServer(("127.0.0.1", 32523), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
upstream = sp.Popen(["sing-box", "run", "-c", "stdin"], stdin=-1, text=True)
upstream.stdin.write(
    json.dumps(
        {
            "log": {"disabled": True},
            "inbounds": [
                {"type": "socks", "listen": "127.0.0.1", "listen_port": 32522}
            ],
            "outbounds": [{"type": "direct"}],
        }
    )
)
upstream.stdin.close()


def transfer():
    out = sp.check_output(
        [
            "curl",
            "-q",
            "-fsS",
            "--max-time",
            "5",
            "--noproxy",
            "",
            "-x",
            "socks5h://127.0.0.1:2080",
            "http://127.0.0.1:32523/",
        ]
    )
    assert out == b"CyberNet-loopback"


try:
    assert not port()
    with tempfile.TemporaryDirectory() as d:
        os.mkdir(os.path.join(d,"cybernet"))
        with open(os.path.join(d,"cybernet","tun.mode"),"w") as pref:
            pref.write("0")
        p = psutil.Popen([cmd], env=dict(os.environ, XDG_CONFIG_HOME=d))
        try:
            wait(lambda: windows(p.pid))
            w = windows(p.pid)[0]
            time.sleep(0.35)
            click(w, 913, 79)
            wait(lambda: len(windows(p.pid)) == 2)
            dialog = next(x for x in windows(p.pid) if x != w)
            xd("windowfocus", dialog)
            click(dialog, 177, 200)
            xd("type", "--delay", 1, "socks5://127.0.0.1:32522#Loopback%20Lab")
            click(dialog, 469, 473)
            wait(lambda: len(windows(p.pid)) == 1)
            time.sleep(0.65)
            click(w, 555, 269)
            xd("mousemove", 5, 5)
            wait(port)
            time.sleep(0.4)
            transfer()
            for _ in range(max(1, duration // 10)):
                report(p, 10)
            child = next(x for x in p.children() if x.name() == "sing-box")
            child.kill()
            wait(lambda: not port())
            t = time.monotonic()
            wait(port, 12)
            time.sleep(0.2)
            transfer()
            print("reconnect verified", round(time.monotonic() - t, 2), flush=True)
            xd("windowunmap", w)
            report(p, 5)
            xd("windowmap", w)
            time.sleep(0.3)
            click(w, 559, 257)
            wait(lambda: not port())
            time.sleep(0.4)
            click(w, 559, 257)
            wait(port)
            time.sleep(0.5)
            transfer()
            p.kill()
            p.wait(timeout=6)
            wait(lambda: not port())
            print("parent crash cleanup verified")
        finally:
            if p.is_running():
                p.kill()
                p.wait()
finally:
    upstream.terminate()
    upstream.wait()
    server.shutdown()
