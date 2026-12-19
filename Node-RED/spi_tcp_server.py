"""ADC2, SPI0 CE0, READY em BCM25 (pino físico 22), TCP local."""
import socket
import select
import struct
import time
import zlib
from collections import Counter

SIZE = 320
HEADER = struct.Struct("<4sIIIiIHBB")
HOST, PORT = "127.0.0.1", 5000


def decode(data):
    if len(data) != SIZE or zlib.crc32(data[:-4]) != int.from_bytes(data[-4:], "little"):
        return None
    magic, seq, tx, hx_time, raw, base, n, valid, flags = HEADER.unpack_from(data)
    if magic != b"ADC2" or not 1 <= n <= 72 or valid > 1:
        return None
    return seq, n, valid, flags


def relay(spi, ready, server):
    clients = set()
    counts = Counter()
    last = None
    start = time.monotonic()
    dummy = [0] * SIZE
    try:
        while True:
            readable, _, _ = select.select([server, *clients], [], [], 0)
            for sock in readable:
                if sock is server:
                    conn, addr = server.accept()
                    conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    conn.setblocking(False)
                    clients.add(conn)
                else:
                    clients.remove(sock)
                    sock.close()
            if ready.value:
                data = bytes(spi.xfer2(dummy))
                header = decode(data)
                if header is None:
                    counts["invalidos"] += 1
                else:
                    seq, n, valid, flags = header
                    if seq != last:
                        if last is not None and seq != (last + 1) % 2**32:
                            counts["lacunas"] += 1
                        last = seq
                        counts["quadros"] += 1
                        counts["ADC"] += n
                        counts["HX_OK"] += valid
                        counts["falhas"] += bool(flags & 3)
                        counts["atrasos"] += bool(flags & 4)
                        for sock in clients.copy():
                            try:
                                sock.sendall(data)
                            except OSError:
                                clients.remove(sock)
                                sock.close()
                time.sleep(0.0003)
            else:
                time.sleep(0.0005)
            now = time.monotonic()
            if now-start >= 5:
                print("clientes=%d ADC_Hz=%.1f" % (len(clients), counts["ADC"]/(now-start)),
                      dict(counts), flush=True)
                counts.clear()
                start = now
    finally:
        for sock in clients:
            sock.close()


def main():
    import spidev
    from gpiozero import DigitalInputDevice
    spi = spidev.SpiDev()
    spi.open(0, 0)
    try:
        spi.max_speed_hz = 500000
        spi.mode = 1
        with DigitalInputDevice(25, pull_up=False) as ready, socket.socket() as server:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((HOST, PORT))
            server.listen(4)
            print("ADC2 SPI modo 1 | READY BCM25 | 127.0.0.1:5000", flush=True)
            relay(spi, ready, server)
    finally:
        spi.close()


if __name__ == "__main__":
    main()
