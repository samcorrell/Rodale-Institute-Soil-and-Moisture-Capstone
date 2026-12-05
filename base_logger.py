"""
base_logger.py
Reads BASE's USB serial output, adds the date and time to every reading,
and saves it to readings.csv, which opens directly in Excel.

Setup (once):   pip3 install pyserial
Run:            python3 base_logger.py
Stop:           Ctrl+C

Close the Arduino Serial Monitor first: only one program can use the port.
"""
import csv
import datetime
import glob
import os
import re
import sys

import serial

# ---------- Settings ----------
PORT = None                # None = find BASE automatically, or e.g. "/dev/cu.usbmodem14301"
BAUD = 115200
CSV_FILE = "readings.csv"  # saved in the folder you run the script from

COLUMNS = ["date", "time", "node", "msg", "temp_c", "moisture_pct",
           "battery_v", "rssi_dbm", "snr_db"]

# Matches BASE's labeled lines, for example:
# Node: S1  Msg: 4  Temp: 21.4 C  Moisture: 35.2 %  Batt: 3.98 V  RSSI: -53  SNR: 13
# The battery part is optional. Lines that don't match (startup messages,
# OnRxTimeout, ...) are skipped.
LINE = re.compile(
    r"Node:\s*(?P<node>\S+)\s+"
    r"Msg:\s*(?P<msg>\S+)\s+"
    r"Temp:\s*(?P<temp>\S+)\s*C\s+"
    r"Moisture:\s*(?P<moist>\S+)\s*%"
    r"(?:\s+Batt:\s*(?P<batt>\S+)\s*V)?"
    r"\s+RSSI:\s*(?P<rssi>\S+)"
    r"\s+SNR:\s*(?P<snr>\S+)"
)


def parse(line):
    """Return the reading's values as a list, or None if the line isn't a reading."""
    m = LINE.search(line)
    if not m:
        return None
    return [m["node"], m["msg"], m["temp"], m["moist"], m["batt"] or "",
            m["rssi"], m["snr"]]


def find_port():
    ports = glob.glob("/dev/cu.usbmodem*")
    if len(ports) == 1:
        return ports[0]
    if not ports:
        sys.exit("No board found. Plug in BASE, or set PORT at the top of this file.")
    sys.exit("More than one board is plugged in: " + ", ".join(ports) +
             "\nSet PORT at the top of this file to BASE's port.")


def main():
    port = PORT or find_port()
    new_file = not os.path.exists(CSV_FILE)

    with serial.Serial(port, BAUD, timeout=1) as ser, \
            open(CSV_FILE, "a", newline="") as f:
        writer = csv.writer(f)
        if new_file:
            writer.writerow(COLUMNS)
        print(f"Logging from {port} to {os.path.abspath(CSV_FILE)}. Press Ctrl+C to stop.")

        while True:
            line = ser.readline().decode(errors="ignore").strip()
            values = parse(line) if line else None
            if values is None:
                continue
            now = datetime.datetime.now()
            row = [now.strftime("%Y-%m-%d"), now.strftime("%H:%M:%S")] + values
            writer.writerow(row)
            f.flush()                      # save each reading right away
            print(", ".join(row))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nStopped.")
