"""Lets an unmodified minichlink use the CH573 programmer over Bluetooth LE.

    pip install bleak
    python ble_bridge.py NAME                 # leave it running
    minichlink -c ws://127.0.0.1 -C funprog -i

The key of the programmer comes from a file with lines "name = 32 hex digits" (--keys, default ch573-keys.conf here).

minichlink speaks the funprog protocol over a WebSocket (always port 80); this passes the messages on to the programmer.
"""
import argparse
import asyncio
import base64
import hashlib
import hmac
import os
import pathlib
import re

from bleak import BleakClient, BleakScanner

SERVICE = "51790001-6e25-4c0e-9d5f-573c5b7a0573"
COMMAND = "51790002-6e25-4c0e-9d5f-573c5b7a0573"
REPLY = "51790003-6e25-4c0e-9d5f-573c5b7a0573"


class Frames:
    """Puts frames (16-bit little-endian length, data) together from packets."""

    def __init__(self):
        self.data = bytearray()

    def add(self, packet):
        self.data += packet
        if len(self.data) < 2:
            return None
        end = 2 + int.from_bytes(self.data[:2], "little")
        if len(self.data) < end:
            return None
        frame, self.data = bytes(self.data[2:end]), bytearray()
        return frame


def read_key(path, name):
    for line in path.read_text().splitlines():
        left, _, right = line.partition("=")
        if left.strip() == name and re.fullmatch("[0-9a-f]{32}", right.strip()):
            return bytes.fromhex(right.strip())
    raise SystemExit(f"Error: no key for {name} in {path}")


class Session:
    """The other half of common/secure.c."""

    def __init__(self, key):
        self.key = key
        self.nonce = os.urandom(16)
        self.count = 0

    def hello(self):
        return b"\xff" + self.nonce

    def start(self, reply):
        if reply == b"\xff":
            raise ConnectionError("this programmer has no key yet, set it over USB")
        both = self.nonce + reply[1:17]
        proof = hmac.digest(self.key, b"P" + both, "sha256")[:16]
        if len(reply) != 33 or not hmac.compare_digest(proof, reply[17:]):
            raise ConnectionError("the programmer has another key")
        self.key = hmac.digest(self.key, b"S" + both, "sha256")

    def tag(self, direction, data):
        return hmac.digest(self.key, direction + self.count.to_bytes(4, "little") + data, "sha256")[:8]

    def command(self, data):
        return self.tag(b"C", data) + data

    def reply(self, frame):
        if not hmac.compare_digest(self.tag(b"R", frame[8:]), frame[:8]):
            raise ConnectionError("a reply with a wrong tag")
        self.count += 1
        return frame[8:]


class Programmer:
    def __init__(self, name, key):
        self.name = name
        self.key = key
        self.session = None
        self.client = None
        self.replies = asyncio.Queue()
        self.frames = Frames()
        self.lock = asyncio.Lock()

    def on_packet(self, _, packet):
        if (frame := self.frames.add(packet)) is not None:
            self.replies.put_nowait(frame)

    async def connect(self):
        if self.client and self.client.is_connected:
            return
        print("Looking for the programmer ...")
        device = await BleakScanner.find_device_by_filter(lambda d, a: a.local_name == self.name, 10)
        if not device:
            raise ConnectionError(f"programmer {self.name} not found over Bluetooth")
        client = BleakClient(device)
        await client.connect()
        self.frames, self.replies = Frames(), asyncio.Queue()
        try:
            await client.start_notify(REPLY, self.on_packet)
            session = Session(self.key)
            session.start(await self.exchange(client, session.hello()))
        except BaseException:
            await client.disconnect()
            raise
        self.client, self.session = client, session
        print(f"Connected to {device.address}, MTU {client.mtu_size}")

    async def exchange(self, client, data):
        frame = len(data).to_bytes(2, "little") + data
        size = client.mtu_size - 3
        for i in range(0, len(frame), size):
            await client.write_gatt_char(COMMAND, frame[i:i + size], response=False)
        return await asyncio.wait_for(self.replies.get(), 10)

    async def transact(self, command):
        async with self.lock:
            await self.connect()
            try:
                return self.session.reply(await self.exchange(self.client, self.session.command(command)))
            except BaseException:
                # A late reply must not answer the next command.
                client, self.client = self.client, None
                await client.disconnect()
                raise


async def accept_websocket(reader, writer):
    """Own code, because minichlink's request is not quite valid: its key is no base64 of 16 bytes."""
    request = (await reader.readuntil(b"\r\n\r\n")).decode("latin1")
    # The programmer can be reached from this computer only, but any web page in its browser could connect here too.
    if re.search(r"^Origin: *https?:", request, re.I | re.M):
        raise ConnectionError("a web page tried to connect, refused")
    key = re.search(r"^Sec-WebSocket-Key: *(\S+)", request, re.I | re.M)
    if not key:
        raise ConnectionError("not a WebSocket request")
    digest = hashlib.sha1((key[1] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()
    writer.write(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 b"Sec-WebSocket-Accept: " + base64.b64encode(digest) + b"\r\n\r\n")


async def read_message(reader):
    """The next binary message, or None when minichlink closes. Messages are at most 266 bytes, so never fragmented."""
    while True:
        head = await reader.readexactly(2)
        if head == b"\r\n":  # minichlink ends its request with one empty line too many
            continue
        length = head[1] & 0x7F
        if length == 126:
            length = int.from_bytes(await reader.readexactly(2), "big")
        elif length == 127:
            raise ConnectionError("message too long")
        mask = await reader.readexactly(4) if head[1] & 0x80 else bytes(4)
        data = bytes(b ^ mask[i & 3] for i, b in enumerate(await reader.readexactly(length)))
        if head[0] & 0x0F == 8:
            return None
        if head[0] & 0x0F == 2:
            return data


def message(data):
    size = bytes([len(data)]) if len(data) < 126 else b"\x7e" + len(data).to_bytes(2, "big")
    return b"\x82" + size + data


async def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("name", help="name of the programmer")
    parser.add_argument("--keys", type=pathlib.Path, default=pathlib.Path(__file__).with_name("ch573-keys.conf"))
    args = parser.parse_args()
    programmer = Programmer(args.name, read_key(args.keys, args.name))

    async def serve(reader, writer):
        try:
            await accept_websocket(reader, writer)
            while (command := await read_message(reader)) is not None:
                # Over a WebSocket minichlink puts 2 bytes in front: unused in a command, the length in a reply.
                reply = await programmer.transact(command[2:])
                writer.write(message(len(reply).to_bytes(2, "big") + reply))
                await writer.drain()
        except (asyncio.IncompleteReadError, ConnectionResetError):
            pass  # minichlink just exits
        except Exception as error:
            print(f"Error: {str(error) or type(error).__name__}")
        finally:
            writer.close()

    async with await asyncio.start_server(serve, "127.0.0.1", 80):
        await programmer.connect()
        print("Ready: minichlink -c ws://127.0.0.1 -C funprog -i")
        await asyncio.Future()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
    except OSError as error:
        raise SystemExit(f"Error: {error}")
