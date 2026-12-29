"""Talk to the Thermal Fusion Camera, over its USB cable or over Wi-Fi.

    python thermalcam.py --port COM3 stat              health report
    python thermalcam.py --port COM3 view              save the picture that is on the screen now
    python thermalcam.py --port COM3 get               show the line-up settings
    python thermalcam.py --port COM3 set zoom=2 heatx=-4.5
    python thermalcam.py --port COM3 defaults          back to the values in config.h
    python thermalcam.py --port COM3 mode night        fusion, thermal, scan or night
    python thermalcam.py --port COM3 hold              freeze the picture, or let it run again
    python thermalcam.py --port COM3 heat zero=1.2     the camera reads 1.2 degrees too warm: take that off
    python thermalcam.py --port COM3 stripes learn     measure the camera chip's own stripes once more
    python thermalcam.py --port COM3 batcheck          test the wire of the battery gauge
    python thermalcam.py --port COM3 wifi              state of Wi-Fi; wifi on, wifi off

    python thermalcam.py --port COM3 wifi-setup        once, over USB: give the camera your Wi-Fi and a key
    python thermalcam.py --port wifi view              every command above, without the cable
    python thermalcam.py --port wifi update ThermalFusionCam.ino.bin

On Linux and macOS the port has a name like /dev/ttyACM0 or /dev/cu.usbmodem1101.
For Wi-Fi, hold the camera's trigger for 3 seconds until the screen says WIFI ON.

Needs Python 3.9 or newer, and: pip install pyserial pillow numpy
"""
import argparse
import concurrent.futures
import getpass
import hashlib
import hmac
import os
import re
import secrets
import socket
import sys
import time

BAUD, FAST_BAUD = 115200, 921600
WIFI_PORT = 4747
HOME = os.path.expanduser("~")
KEY_FILE = os.path.join(HOME, ".thermalcam_key")        # shared secret of this computer and the camera
ADDRESS_FILE = os.path.join(HOME, ".thermalcam_ip")     # where the camera was found last time
COMMANDS = ("stat", "get", "set", "defaults", "mode", "hold", "heat", "stripes", "batcheck", "wifi")


def fail(text):
    raise SystemExit(text)


# ---------------------------------------------------------------- USB
class UsbLink:
    def __init__(self, port):
        import serial
        self.port = serial.Serial()
        self.port.port, self.port.baudrate, self.port.timeout = port, BAUD, 0.3
        self.port.dtr = self.port.rts = False            # both off before opening: the board is not restarted
        try:
            self.port.open()
        except serial.SerialException as e:
            fail(f"Cannot open {port}: {e}")
        time.sleep(0.1)
        self.port.write(b"\n")                           # ends half a command that may still be there
        time.sleep(0.1)
        self.port.reset_input_buffer()

    def send(self, data):
        self.port.write(data)

    def receive(self):
        return self.port.read(max(1, self.port.in_waiting))

    def forget(self):
        self.port.reset_input_buffer()

    def speed(self, baud):
        self.port.baudrate = baud

    def close(self):
        self.port.close()


# ---------------------------------------------------------------- Wi-Fi
def load_key():
    if not os.path.exists(KEY_FILE):
        fail("This computer has no key yet. Run wifi-setup once with the USB cable.")
    with open(KEY_FILE, "rb") as f:
        return f.read()


def greet(address, timeout):
    """Is there a camera at this address? Returns the open connection and its greeting."""
    try:
        s = socket.create_connection((address, WIFI_PORT), timeout=timeout)
        s.settimeout(3)
        words = s.makefile("rb").readline().decode("ascii", "replace").split()
        if words[:2] == ["THERMALCAM", "1"] and len(words) == 3:
            return s, words[2]
        s.close()
    except (OSError, ValueError):
        pass
    return None


def find_camera():
    """The last known address first, then the whole home network."""
    if os.path.exists(ADDRESS_FILE):
        with open(ADDRESS_FILE) as f:
            address = f.read().strip()
        found = address and greet(address, 1.5)
        if found:
            return address, found
    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        probe.connect(("192.0.2.1", 9))                  # sends nothing, only tells which address this computer uses
        network = probe.getsockname()[0].rsplit(".", 1)[0]
    except OSError:
        return None, None
    finally:
        probe.close()
    addresses = [f"{network}.{i}" for i in range(1, 255)]
    with concurrent.futures.ThreadPoolExecutor(64) as pool:
        for address, found in zip(addresses, pool.map(lambda a: greet(a, 0.6), addresses)):
            if found:
                with open(ADDRESS_FILE, "w") as f:
                    f.write(address)
                return address, found
    return None, None


class WifiLink:
    def __init__(self, wait=0):
        end = time.time() + wait
        while True:
            self.address, found = find_camera()
            if found or time.time() > end:
                break
            time.sleep(1)
        if not found:
            fail("No camera on the network. Hold its trigger for 3 seconds until the screen says WIFI ON.")
        self.socket, greeting = found
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        # What it means if the camera hangs up: during the greeting, that the key is wrong.
        self.lost = "The camera does not accept this computer's key. Run wifi-setup again with the USB cable."
        self.send(hmac.new(load_key(), greeting.encode(), hashlib.sha256).hexdigest().encode() + b"\n")
        if read_line(self, 12) != "ok":
            fail(self.lost)
        self.lost = "The camera has closed the connection."

    def send(self, data):
        self.socket.settimeout(130)                      # the camera waits 120 s for a new program
        try:
            self.socket.sendall(data)
        except OSError:
            fail(self.lost)

    def receive(self):
        self.socket.settimeout(0.3)
        try:
            data = self.socket.recv(65536)
        except (TimeoutError, socket.timeout):
            return b""
        except OSError:
            data = b""
        if not data:
            fail(self.lost)
        return data

    def forget(self):
        self.receive()

    def speed(self, baud):
        pass

    def close(self):
        self.socket.close()


def connect(port, wait=0):
    return WifiLink(wait) if port == "wifi" else UsbLink(port)


# ---------------------------------------------------------------- commands
def read_line(link, seconds):
    end, text = time.time() + seconds, b""
    while time.time() < end:
        text += link.receive()
        if b"\n" in text:
            return text.split(b"\n", 1)[0].decode("utf-8", "replace").strip()
    return None


def ask(link, command, seconds=8):
    """Sends one command and returns the camera's answer, a line that begins with ok or error."""
    link.forget()
    link.send(command.encode() + b"\n")
    end, text = time.time() + seconds, b""
    while time.time() < end:
        text += link.receive()
        *lines, _ = text.split(b"\n")
        for line in lines:
            line = line.decode("utf-8", "replace").strip()
            if line.startswith(("ok", "error")):
                return line
    fail("The camera does not answer.")


def fields(line):
    return dict(re.findall(r'(\w+)=("[^"]*"|\S+)', line))


def read_picture(data):
    """Takes the picture out of the answer to "view": a line with its size, the dots, and END with their sum.
    None: not all of it is there yet. KeyError or ValueError: it was damaged on the way."""
    import numpy as np
    start = data.find(b"VIEW 1 ")
    stop = data.find(b"\n", start)
    if start < 0 or stop < 0:
        return None
    head = fields(data[start:stop].decode("ascii", "replace"))
    width, height = int(head["w"]), int(head["h"])
    pixels = data[stop + 1:stop + 1 + width * height * 2]
    tail = data[stop + 1 + width * height * 2:]
    if len(tail) < 13:
        return None
    if tail[:3] != b"END" or int(tail[4:12], 16) != sum(pixels) & 0xFFFFFFFF:
        raise ValueError
    v = np.frombuffer(pixels, ">u2").reshape(height, width).astype(np.uint32)
    return np.stack([(v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], -1).astype(np.uint8)


def fetch_view(link, usb):
    """The picture on the screen as a numpy array. If it arrives damaged, it is asked for again."""
    for _ in range(4):
        if usb:
            ask(link, f"baud {FAST_BAUD}")
            time.sleep(0.05)
            link.speed(FAST_BAUD)
            time.sleep(0.05)
        link.forget()
        link.send(b"view\n")
        picture, data, end = None, b"", time.time() + 8
        try:
            while picture is None and time.time() < end:
                data += link.receive()
                picture = read_picture(data)
        except (KeyError, ValueError):
            pass
        if usb:
            link.send(b"\nbaud 115200\n")
            time.sleep(0.15)
            link.speed(BAUD)
        if picture is not None:
            return picture
        time.sleep(3.2)                                  # by then the board is back at its usual speed
        link.speed(BAUD)
    fail("The picture did not arrive undamaged. Try again.")


def view(port, name):
    from PIL import Image
    link = connect(port)
    picture = fetch_view(link, port != "wifi")
    link.close()
    name = name or time.strftime("view_%Y%m%d_%H%M%S.png")
    Image.fromarray(picture).save(name)
    print("saved", name)


def wifi_setup(port):
    if port == "wifi":
        fail("wifi-setup needs the USB cable: --port COM3, for example.")
    name = input("Name of your Wi-Fi (2.4 GHz): ").strip()
    password = getpass.getpass("Password (stays hidden): ")
    if not os.path.exists(KEY_FILE):
        with open(KEY_FILE, "wb") as f:
            f.write(secrets.token_bytes(32))
        if os.name == "posix":
            os.chmod(KEY_FILE, 0o600)
    link = connect(port)
    # An open network has no password. Something must stand there all the same, so a zero is sent.
    answer = ask(link, f"wifi set {name.encode().hex()} {password.encode().hex() or '00'} {load_key().hex()}", 15)
    end = time.time() + 40
    while "wifi=waiting" not in answer and not answer.startswith("error") and time.time() < end:
        time.sleep(1)
        answer = ask(link, "wifi")
        if "wifi=off" in answer:
            fail("The camera could not join this network. Check the name and the password, then try again.")
    link.close()
    if "wifi=waiting" not in answer:
        fail(f"No connection: {answer}")
    print("The camera is on your Wi-Fi. From now on use --port wifi.")


def update(file):
    """Sends a new program. It stays if it runs well for a minute. If not, the old one is back after three minutes."""
    with open(file, "rb") as f:
        data = f.read()
    if len(data) < 100000 or data[0] != 0xE9:
        fail("This is not a program for the camera. Take the file that ends in .ino.bin.")
    mine = data[0xB0:0xB4].hex()                         # the program's own mark, as "stat" tells it
    link = WifiLink(wait=20)
    link.forget()
    link.send(f"update {len(data)} {hmac.new(load_key(), data, hashlib.sha256).hexdigest()}\n".encode())
    answer = read_line(link, 20) or "no answer"
    if answer != "ok send":
        fail(f"Not accepted: {answer}")
    link.send(data)
    answer = read_line(link, 130) or "no answer"
    link.close()
    if not answer.startswith("ok starting"):
        fail(f"Not taken, the old program stays: {answer}")
    print("Sent. The camera restarts and tries the new program. This takes one to three minutes.")
    end = time.time() + 260
    while time.time() < end:
        time.sleep(8)
        try:
            link = WifiLink(wait=40)
            now = fields(ask(link, "stat"))
            link.close()
        except (OSError, SystemExit):
            continue
        if now.get("prog") != mine:
            fail("The new program did not work. The camera has gone back to the old one.")
        if now.get("trial") == "0":
            print("The new program works and stays.")
            return
    fail("No clear answer. Ask the camera again with: --port wifi stat")


def main():
    if sys.version_info < (3, 9):
        fail("Python 3.9 or newer is needed.")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", required=True, help="COM3, /dev/ttyACM0 ... or wifi")
    parser.add_argument("command", choices=(*COMMANDS, "view", "wifi-setup", "update"))
    parser.add_argument("rest", nargs="*")
    a = parser.parse_args()
    if a.command == "view":
        view(a.port, a.rest[0] if a.rest else None)
    elif a.command == "wifi-setup":
        wifi_setup(a.port)
    elif a.command == "update":
        if len(a.rest) != 1:
            fail("Which file? For example: update ThermalFusionCam.ino.bin")
        update(a.rest[0])
    else:
        link = connect(a.port)
        answer = ask(link, " ".join([a.command, *a.rest]))
        link.close()
        print(answer)
        sys.exit(answer.startswith("error"))


if __name__ == "__main__":
    try:
        main()
    except OSError as error:                             # the cable is pulled, a file is not there
        fail(str(error))
