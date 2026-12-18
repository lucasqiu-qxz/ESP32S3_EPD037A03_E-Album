"""Check that the last displayed photo survived a reboot. Requires a connected album."""
import argparse
import re
import time

import serial


def query(port):
    port.reset_input_buffer()
    port.write(b"?")
    result = {}
    until = time.monotonic() + 2
    while time.monotonic() < until:
        line = port.readline().decode("ascii", "replace")
        if not line or line.startswith(("Album ", "AP ")):
            continue
        result.update(re.findall(r"([a-z_]+)=([a-z0-9]+)", line))
        if "clock" in result:
            return result
    raise RuntimeError("Incomplete status reply")


def verify(status, slot):
    expected = dict(page="photo", slot=f"{slot:02}", panel="idle", fs="1",
                    retained_boot="1", frames="0", refresh_busy="0",
                    frame_ms="0", transfer_ms="0", refresh_ms="0")
    for field, value in expected.items():
        if status.get(field) != value:
            raise RuntimeError(f"{field} should be {value}, got {status.get(field)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("slot", type=int, help="last displayed photo ID, 1 to 50")
    args = parser.parse_args()
    device = serial.Serial(port=None, baudrate=115200, timeout=0.2, write_timeout=2)
    device.port, device.rts, device.dtr = args.port, False, True
    device.open()
    try:
        time.sleep(0.35)
        before = query(device)
        verify(before, args.slot)
        # Request the already active page. Never write a photo or force a redraw.
        device.write(b"a")
        time.sleep(0.6)
        after = query(device)
        verify(after, args.slot)
        if int(after["uptime_ms"]) <= int(before["uptime_ms"]):
            raise RuntimeError("Unexpected restart")
        print(f"PASS: retained slot {args.slot:02}, zero transfers and zero refreshes")
    finally:
        device.close()


if __name__ == "__main__":
    main()
