"""Configure XRift Now over USB without echoing secrets."""

import argparse
import getpass
import re
import time
import warnings

import serial


def wait_for(device, expected):
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        line = device.readline().decode(errors="replace").rstrip()
        if line:
            print(line, flush=True)
        if line == expected:
            return
        if line == "Credential clear failed":
            raise SystemExit("The saved settings could not be cleared.")
        if line == "Standby setting save failed":
            raise SystemExit("The standby setting could not be saved.")
        if line in ("Quiet hours save failed", "Invalid quiet hours"):
            raise SystemExit(line)
    raise SystemExit(f"Timed out waiting for {expected!r} from the device.")


def quiet_command(value):
    if value.lower() == "off":
        return "QUIET OFF"
    match = re.fullmatch(r"([01][0-9]|2[0-3]):([0-5][0-9])-([01][0-9]|2[0-3]):([0-5][0-9])", value)
    if not match:
        raise argparse.ArgumentTypeError("use HH:MM-HH:MM or off")
    start_hour, start_minute, end_hour, end_minute = map(int, match.groups())
    start = start_hour * 60 + start_minute
    end = end_hour * 60 + end_minute
    if start == end:
        raise argparse.ArgumentTypeError("start and end must differ")
    return f"QUIET {start} {end}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Confirmed CoreS3 SE serial port, for example COM3")
    parser.add_argument("--instances", action="store_true", help="Supply a read:instances API key")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--remember", action="store_true", help="Save settings after the first successful fetch")
    mode.add_argument("--forget", action="store_true", help="Stop the connection and clear saved settings")
    mode.add_argument("--standby", choices=("on", "sleep", "off"), help="Save the display standby setting")
    mode.add_argument("--quiet-hours", type=quiet_command, metavar="HH:MM-HH:MM|off",
                      help="Save the daily notification mute period in Japan time")
    args = parser.parse_args()
    if args.quiet_hours:
        if args.instances:
            parser.error("--quiet-hours does not take credentials")
        with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=2) as device:
            device.write((args.quiet_hours + "\n").encode("ascii"))
            wait_for(device, "Quiet hours saved")
        return
    if args.standby:
        if args.instances:
            parser.error("--standby does not take credentials")
        expected = {
            "on": "Standby enabled",
            "sleep": "Standby sleep enabled",
            "off": "Standby disabled",
        }[args.standby]
        with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=2) as device:
            device.write(f"STANDBY {args.standby.upper()}\n".encode("ascii"))
            wait_for(device, expected)
        return
    if args.forget:
        if args.instances:
            parser.error("--forget does not take credentials")
        with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=2) as device:
            device.write(b"FORGET\n")
            wait_for(device, "Credentials cleared")
        return
    if args.remember and not args.instances:
        parser.error("--remember requires --instances")

    ssid = input("Wi-Fi SSID: ").encode()
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        password = getpass.getpass("Wi-Fi password: ").encode()
        key = getpass.getpass("XRift API key: ").encode() if args.instances else b""
    if not (1 <= len(ssid) <= 32 and 8 <= len(password) <= 63):
        parser.error("SSID must be 1–32 bytes and password must be 8–63 bytes")
    if any(char in ssid + password for char in (0, 9, 10, 13)):
        parser.error("SSID and password may not contain NUL, tabs or line breaks")
    if args.instances and (
        not key.startswith(b"xrift_sk_")
        or not 9 < len(key) <= 128
        or not all(33 <= char <= 126 for char in key)
    ):
        parser.error("Enter a scoped XRift API key in xrift_sk_ format")

    with serial.Serial(args.port, 115200, timeout=0.5, write_timeout=2) as device:
        if args.instances:
            device.write(b"SETUP\n")
            wait_for(device, "Setup ready")
            if args.remember:
                device.write(b"REMEMBER\n")
            device.write(b"KEY\t" + key + b"\n")
            del key
        device.write(b"WIFI\t" + ssid + b"\t" + password + b"\n")
        del password
        print("Watching device logs. Press Ctrl+C to stop.")
        try:
            while True:
                line = device.readline()
                if line:
                    print(line.decode(errors="replace").rstrip(), flush=True)
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
