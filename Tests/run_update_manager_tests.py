#!/usr/bin/env python3
"""Arranca o servidor de teste, corre o executável de testes do UpdateManager e termina o servidor."""
import os, subprocess, sys, time, socket
exe = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
with socket.socket() as s:
    s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]
srv = subprocess.Popen([sys.executable, os.path.join(here, "update_server.py"), str(port)])
try:
    time.sleep(1.0)
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    sys.exit(subprocess.call([exe, str(port)], env=env, timeout=240))
finally:
    srv.terminate()
