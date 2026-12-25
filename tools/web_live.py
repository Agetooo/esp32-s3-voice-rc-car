#!/usr/bin/env python3
"""Serve web/ on this computer and stream the remote's MQTT telemetry to it."""
import getpass
import http.server
import queue
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import webbrowser
from functools import partial
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDKCONFIG = ROOT / "server_remote" / "sdkconfig"
BROKER_PORT = 1883
WEB_PORT = 8137
URL = f"http://localhost:{WEB_PORT}/"

clients = set()
clients_lock = threading.Lock()
last_status = None


def setting(name):
    """Read a string that setup_remote.py saved."""
    text = SDKCONFIG.read_text(encoding="utf-8") if SDKCONFIG.exists() else ""
    match = re.search(rf'^CONFIG_{name}="(.*)"$', text, re.M)
    return re.sub(r"\\(.)", r"\1", match.group(1)) if match else ""


def program(name):
    found = shutil.which(name)
    for prefix in ("/opt/homebrew/opt/mosquitto", "/usr/local/opt/mosquitto"):
        for folder in ("sbin", "bin"):
            path = Path(prefix, folder, name)
            if not found and path.exists():
                found = str(path)
    return found or sys.exit(f"Không tìm thấy {name}. Cài bằng lệnh: brew install mosquitto")


def broker_running():
    with socket.socket() as probe:
        probe.settimeout(1)
        return probe.connect_ex(("127.0.0.1", BROKER_PORT)) == 0


def start_broker():
    if broker_running():
        print("Mosquitto đang chạy sẵn.")
        return None
    broker = subprocess.Popen([program("mosquitto"), "-c", "tools/mosquitto/rccar.conf"], cwd=ROOT)
    for _ in range(20):
        if broker_running():
            print("Đã bật Mosquitto.")
            return broker
        try:
            broker.wait(0.25)
            break
        except subprocess.TimeoutExpired:
            pass
    broker.terminate()
    sys.exit("Không bật được Mosquitto. Hãy gửi các dòng lỗi phía trên cho Claude.")


def broadcast(event, data):
    global last_status
    message = f"event: {event}\ndata: {data}\n\n".encode()
    with clients_lock:
        if event == "status":
            last_status = message
        for client in clients:
            if not client.full():
                client.put_nowait(message)


def read_mqtt(subscriber):
    for line in subscriber.stdout:
        topic, _, payload = line.rstrip("\n").partition("\t")
        broadcast(topic.rpartition("/")[2], payload)


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/events":
            super().do_GET()
            return
        inbox = queue.Queue(maxsize=100)
        with clients_lock:
            if last_status:
                inbox.put_nowait(last_status)
            clients.add(inbox)
        try:
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            while True:
                try:
                    message = inbox.get(timeout=5)
                except queue.Empty:
                    message = b": keep-alive\n\n"
                self.wfile.write(message)
                self.wfile.flush()
        except OSError:
            pass
        finally:
            with clients_lock:
                clients.discard(inbox)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True


def main():
    try:
        server = Server(("127.0.0.1", WEB_PORT), partial(Handler, directory=ROOT / "web"))
    except OSError:
        print("Trang web đã mở sẵn ở một cửa sổ khác.")
        webbrowser.open(URL)
        return
    broker = start_broker()
    topic = setting("RC_MQTT_TOPIC") or "rccar"
    user = setting("RC_MQTT_USER") or "rccar"
    password = setting("RC_MQTT_PASSWORD") or getpass.getpass("Mật khẩu Mosquitto: ")
    subscriber = None
    try:
        # A private options file keeps the password out of the process list.
        with tempfile.TemporaryDirectory() as folder:
            options = Path(folder, "mosquitto_sub")
            options.touch(mode=0o600)
            options.write_text(f"-u {user}\n-P {password}\n", encoding="utf-8")
            subscriber = subprocess.Popen(
                [program("mosquitto_sub"), "-h", "127.0.0.1", "-p", str(BROKER_PORT),
                 "-t", f"{topic}/telemetry", "-t", f"{topic}/status", "-F", "%t\t%p"],
                env={"XDG_CONFIG_HOME": folder}, stdout=subprocess.PIPE, text=True,
                encoding="utf-8", errors="replace", bufsize=1)
            threading.Thread(target=read_mqtt, args=(subscriber,), daemon=True).start()
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                subscriber.wait(1.5)
            except subprocess.TimeoutExpired:
                print(f"Đã mở {URL}\nGiữ cửa sổ này khi xem web. Bấm Ctrl + C để tắt.")
                webbrowser.open(URL)
            subscriber.wait()
        print("Mosquitto từ chối hoặc đã tắt. Kiểm tra lại mật khẩu Mosquitto.")
    except KeyboardInterrupt:
        print("\nĐã tắt.")
    finally:
        for process in (subscriber, broker):
            if process and process.poll() is None:
                process.terminate()


if __name__ == "__main__":
    main()
