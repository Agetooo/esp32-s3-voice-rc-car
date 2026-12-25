#!/usr/bin/env python3
"""Ask for the Wi-Fi and broker settings and save them in server_remote/sdkconfig."""
import getpass
import subprocess
import sys
from pathlib import Path

SDKCONFIG = Path(__file__).resolve().parent.parent / "server_remote" / "sdkconfig"


def mac_ip():
    for interface in ("en0", "en1"):
        try:
            result = subprocess.run(["ipconfig", "getifaddr", interface],
                                    capture_output=True, text=True)
        except OSError:
            return ""
        if result.stdout.strip():
            return result.stdout.strip()
    return ""


def ask(prompt, secret=False, limit=64):
    while True:
        value = (getpass.getpass if secret else input)(prompt)
        if value and len(value.encode()) <= limit:
            return value
        print(f"  Không được để trống hoặc dài quá {limit} ký tự, nhập lại nhé.")


def save(path, values):
    lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    for key, value in values.items():
        quoted = value.replace("\\", "\\\\").replace('"', '\\"')
        line = f'{key}="{quoted}"'
        for i, old in enumerate(lines):
            if old.startswith(f"{key}="):
                lines[i] = line
                break
        else:
            lines.append(line)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    path.chmod(0o600)


def main():
    ip = mac_ip()
    if not ip:
        sys.exit("Mac chưa có Wi-Fi. Kết nối vào hotspot rồi chạy lại.")
    print(f"IP của Mac: {ip} (Mac phải đang dùng hotspot mà tay cầm sẽ vào)")
    values = {
        "CONFIG_RC_WIFI_SSID": ask("Tên Wi-Fi (hotspot): ", limit=32).strip(),
        "CONFIG_RC_WIFI_PASSWORD": ask("Mật khẩu Wi-Fi (không hiện chữ): ", secret=True),
        "CONFIG_RC_MQTT_PASSWORD": ask("Mật khẩu Mosquitto (không hiện chữ): ", secret=True),
        "CONFIG_RC_MQTT_USER": "rccar",
        "CONFIG_RC_MQTT_URI": f"mqtt://{ip}:1883",
    }
    save(SDKCONFIG, values)
    print("Đã lưu. Giờ có thể build.")


if __name__ == "__main__":
    main()
