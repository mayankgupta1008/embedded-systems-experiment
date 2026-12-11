"""Read a serial port WITHOUT resetting the board. Usage: python -I serial_tail.py <port> <seconds>
Needs pyserial (PlatformIO ships it: ~/.platformio/penv/bin/python)."""
import sys, time
import serial

s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.2
s.dtr = False  # keep DTR/RTS low on open so the USB-Serial-JTAG reset logic doesn't fire
s.rts = False
s.open()
end = time.time() + float(sys.argv[2])
while time.time() < end:
    data = s.read(4096)
    if data:
        sys.stdout.write(data.decode("utf-8", "replace"))
        sys.stdout.flush()
s.close()
