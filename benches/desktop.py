"""Xvfb with no window manager, default font size, Linux only. Does not use real profiles."""

import os, psutil, subprocess as sp, sys, tempfile, time, statistics


def tool(*args):
    return sp.run(
        ["xdotool", *map(str, args)], stdout=-1, stderr=-1, text=True
    ).stdout.strip()


def bench(cmd):
    samples = []
    with tempfile.TemporaryDirectory() as d:
        for i in range(5):
            t = time.monotonic()
            p = sp.Popen([cmd], env=dict(os.environ, XDG_CONFIG_HOME=d))
            try:
                while not tool(
                    "search", "--onlyvisible", "--pid", p.pid, "--name", "CyberNet"
                ):
                    assert time.monotonic() - t < 12
                    time.sleep(0.005)
                samples.append(round((time.monotonic() - t) * 1000))
                time.sleep(0.25)
                proc = psutil.Process(p.pid)
                if i == 4:
                    print(
                        cmd,
                        os.stat(cmd).st_size,
                        samples,
                        "median",
                        statistics.median(samples),
                        "RSS",
                        round(proc.memory_info().rss / 2**20, 2),
                        "PSS",
                        round(proc.memory_full_info().pss / 2**20, 2),
                        "idle",
                        proc.cpu_percent(5),
                        flush=True,
                    )
            finally:
                p.terminate()
                p.wait()


for cmd in sys.argv[1:]:
    bench(cmd)
