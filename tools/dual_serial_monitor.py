"""Log the two USB Serial/JTAG ports and send stdin commands to the remote."""

import argparse
import sys
from datetime import datetime
from pathlib import Path
from threading import Event, Lock, Thread

import serial


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--remote", required=True)
    parser.add_argument("--vehicle", required=True)
    parser.add_argument("--log", type=Path, default=Path("dual-serial.log"))
    args = parser.parse_args()
    if args.remote.casefold() == args.vehicle.casefold():
        parser.error("Select two different serial ports")

    done = Event()
    output = Lock()
    with (
        serial.Serial(args.remote, 115200, timeout=0.2, write_timeout=1) as remote,
        serial.Serial(args.vehicle, 115200, timeout=0.2, write_timeout=1) as vehicle,
        args.log.open("a", encoding="utf-8", buffering=1) as log,
    ):
        def record(role, message):
            timestamp = datetime.now().astimezone().isoformat(timespec="milliseconds")
            line = f"{timestamp} [{role}] {message}"
            with output:
                print(line, flush=True)
                log.write(line + "\n")

        def read(port, role):
            pending = bytearray()
            try:
                while not done.is_set():
                    pending.extend(port.read(port.in_waiting or 1))
                    while b"\n" in pending:
                        line, _, rest = pending.partition(b"\n")
                        pending = bytearray(rest)
                        record(role, line.rstrip(b"\r").decode("utf-8", errors="replace"))
                    if len(pending) > 4096:
                        record(role, pending.decode("utf-8", errors="replace"))
                        pending.clear()
            except serial.SerialException as exc:
                if not done.is_set():
                    record(role, f"Serial error: {exc}")

        readers = [Thread(target=read, args=(port, role)) for port, role in
                   ((remote, "REMOTE"), (vehicle, "VEHICLE"))]
        for reader in readers:
            reader.start()
        try:
            for line in sys.stdin:
                command = line.strip()
                if command:
                    record("INPUT", command)
                    remote.write((command + "\n").encode("utf-8"))
        except KeyboardInterrupt:
            pass
        finally:
            done.set()
            for reader in readers:
                reader.join()


if __name__ == "__main__":
    main()
