"""Query an E-Album, or change its page and wait for the EPD to settle."""
import argparse
import re
import time
import serial

COMMANDS = {"status": "", "bars": "b", "album": "a", "next": "n",
            "previous": "p", "calendar": "c", "retry": "r"}


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("port", help="e.g. COM8")
    args.add_argument("action", choices=COMMANDS, default="status", nargs="?")
    args.add_argument("--sync", action="store_true", help="set time from this computer")
    args.add_argument("--access", action="store_true", help="show private phone access details")
    args.add_argument("--wait", action="store_true", help="poll until idle or fault")
    opt = args.parse_args()
    with serial.Serial(port=None, baudrate=115200, timeout=0.2, write_timeout=2) as device:
        device.port = opt.port
        device.rts = False
        device.dtr = True
        device.open()
        time.sleep(0.35)
        device.reset_input_buffer()
        command = ("t%d" % time.time() if opt.sync else "") + COMMANDS[opt.action]
        if command:
            device.write(command.encode("ascii"))
            time.sleep(0.4)
        started = time.monotonic()
        while True:
            device.write(b"?")
            lines = []
            state = None
            until = time.monotonic() + 1.5
            while time.monotonic() < until:
                line = device.readline().decode("utf-8", "replace").strip()
                if not line:
                    if state:
                        break
                    continue
                if not opt.access and ("password=" in line or "http://" in line):
                    continue
                lines.append(line)
                match = re.search(r"panel=(idle|busy|fault)", line)
                if match:
                    state = match[1]
            if state == "idle" or not opt.wait or state == "fault":
                print("\n".join(lines))
                if not state:
                    raise SystemExit("No album reply. Check port and USB/COM build environment.")
                return int(state == "fault")
            if time.monotonic() - started > 75:
                raise SystemExit("Timeout waiting for the display")
            time.sleep(1)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except serial.SerialException as exc:
        raise SystemExit(f"Serial connection failed. Check the USB cable and port, "
                         f"close any other serial monitor and retry. {exc}") from None
