import socket
import struct
import time
import spidev

PAYLOAD_SIZE = 9
HOST = '127.0.0.1'
PORT = 5000

def main():
    spi = spidev.SpiDev()
    spi.open(0, 0)
    spi.max_speed_hz = 500000
    spi.mode = 0

    server_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server_sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server_sock.bind((HOST, PORT))
    server_sock.listen(1)

    print(f"[SPI-TCP] Servidor ativo em {HOST}:{PORT}...")

    while True:
        client_sock, addr = server_sock.accept()
        print(f"[SPI-TCP] Node-RED conectado a partir de {addr}")
        
        try:
            while True:
                # Transação SPI
                raw_bytes = bytes(spi.xfer2([0] * PAYLOAD_SIZE))
                
                # Valida o byte de status (offset 8)
                status = raw_bytes[8]
                
                # Só envia para o Node-RED se o status for 1 (leitura válida do ESP32)
                if status == 1:
                    client_sock.sendall(raw_bytes)
                
                # Pequeno intervalo para dar tempo do ESP32 armar a próxima transação
                time.sleep(0.005) # 5 ms

        except (BrokenPipeError, ConnectionResetError):
            print("[SPI-TCP] Node-RED desconectou.")
        finally:
            client_sock.close()

if __name__ == "__main__":
    main()