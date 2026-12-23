"""Record the three App 4 songs and an Everlong repeat over the Arduino console."""
import argparse
from datetime import datetime
from pathlib import Path
import time

import serial


def capture(port, directory, run, index, track):
    path = directory / f"{run:02d}_{track}.log"
    print(f"Recording {path}", flush=True)
    session = None
    deadline = time.monotonic() + 15
    with path.open("xb") as log:
        port.write(f"GH_SYNC START {index}\n".encode("ascii"))
        try:
            while time.monotonic() < deadline:
                raw = port.readline()
                if not raw:
                    continue
                log.write(raw)
                fields = raw.decode("ascii", "replace").strip().split(",")
                if fields[0] == "GH_SYNC_REJECT":
                    raise SystemExit("Command rejected. " + ",".join(fields[2:]))
                if fields[0] == "GH_SYNC_BEGIN":
                    session = fields[1]
                    if f"track={track}" not in fields:
                        raise RuntimeError("Unexpected song. Check GH_SYNC LIST.")
                if session and fields[:2] == ["GH_SYNC_END", session]:
                    print(raw.decode("ascii", "replace").strip(), flush=True)
                    session = None
                    if fields[2] != "EOF":
                        raise SystemExit("Session ended early. See the saved log.")
                    return
                if session and fields[:2] == ["GH_SYNC_STATUS", session]:
                    log.flush()
                    deadline = time.monotonic() + 15
            raise TimeoutError("Missing session or status. Check the port and firmware.")
        finally:
            if session:
                port.write(b"GH_SYNC STOP\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Arduino serial port, e.g. COM7")
    parser.add_argument("--out", type=Path, default=Path("gh_sync_logs"))
    args = parser.parse_args()
    with serial.Serial(args.port, 115200, timeout=1, write_timeout=2) as port:
        input("Select the App 4 song menu on the panel, then press Enter here. ")
        port.reset_input_buffer()
        directory = args.out / datetime.now().strftime("%Y%m%d_%H%M%S")
        directory.mkdir(parents=True)
        for run, (index, track) in enumerate(
            [(1, 8700), (2, 8701), (3, 8702), (3, 8702)], start=1
        ):
            capture(port, directory, run, index, track)
            time.sleep(0.5)


if __name__ == "__main__":
    main()
