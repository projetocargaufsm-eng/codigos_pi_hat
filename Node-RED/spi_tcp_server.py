"""SPI0 CE0 -> TCP local. Um quadro de 12 bytes por amostra nova."""
import socket
import struct
import time
import select
from collections import Counter
import spidev

FRAME = struct.Struct("<IiBBH")
HOST, PORT = "127.0.0.1", 5000


def relay(spi, server):
    clients = set()
    last = None
    counts = Counter()
    report = time.monotonic() + 5
    example = "-"
    sample = "-"
    try:
        while True:
            readable, _, _ = select.select([server, *clients], [], [], 0)
            for sock in readable:
                if sock is server:
                    conn, addr = server.accept()
                    conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    conn.setblocking(False)
                    clients.add(conn)
                    print("Cliente conectado:", addr, flush=True)
                else:
                    # Canal unidirecional. Leitura sinaliza EOF ou dados inesperados.
                    clients.remove(sock)
                    sock.close()
            data = bytes(spi.xfer2([0] * FRAME.size))
            if len(data) != FRAME.size or not any(data):
                counts["vazios_ou_curtos"] += 1
            else:
                ts, raw, hx, mat, pad = FRAME.unpack(data)
                if hx > 1 or mat > 1 or pad:
                    counts["invalidos"] += 1
                    example = data.hex()
                elif ts == last:
                    counts["repetidos"] += 1
                else:
                    last = ts
                    sample = (ts, raw, hx, mat)
                    counts["novos"] += 1
                    counts["HX_OK"] += hx
                    for sock in clients.copy():
                        try:
                            sock.sendall(data)
                            counts["envios"] += 1
                        except OSError:
                            # Nunca continuar uma transmissão parcial no mesmo stream.
                            clients.remove(sock)
                            sock.close()
            if time.monotonic() >= report:
                print("5s clientes=%d novos=%d HX_OK=%d envios=%d vazios_ou_curtos=%d invalidos=%d repetidos=%d ultimo(us,raw,hx,tapete)=%s invalido_hex=%s" %
                      (len(clients), counts["novos"], counts["HX_OK"], counts["envios"],
                       counts["vazios_ou_curtos"], counts["invalidos"], counts["repetidos"], sample, example), flush=True)
                counts.clear()
                sample = example = "-"
                report = time.monotonic() + 5
            time.sleep(0.005)
    finally:
        for sock in clients:
            sock.close()


def main():
    spi = spidev.SpiDev()
    spi.open(0, 0)
    try:
        spi.max_speed_hz = 500000
        spi.mode = 0
        with socket.socket() as server:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((HOST, PORT))
            server.listen(4)
            print("SPI0 CE0 modo 0, 500 kHz -> TCP 127.0.0.1:5000", flush=True)
            relay(spi, server)
    finally:
        spi.close()


if __name__ == "__main__":
    main()
