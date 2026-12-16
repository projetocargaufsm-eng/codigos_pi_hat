import spidev
import socket
import time

# Configuracao do SPI Master (SPI0, CE0)
spi = spidev.SpiDev()
spi.open(0, 0)                  # Bus 0, Device 0 (GPIO 8 / CE0)
spi.max_speed_hz = 500000       # Clock de 500 kHz
spi.mode = 0                    # SPI Mode 0

# Socket UDP para comunicacao local com o Node-RED
UDP_IP = "127.0.0.1"
UDP_PORT = 5005
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

PAYLOAD_SIZE = 9 # 4 + 4 + 1 bytes

print("Raspberry Pi iniciado como SPI Master. Lendo a cada 100ms...")

try:
    while True:
        # O Master envia 9 bytes zerados para gerar o clock e ler a resposta do Slave
        dummy_tx = [0] * PAYLOAD_SIZE
        raw_data = spi.xfer2(dummy_tx)
        
        if raw_data and len(raw_data) == PAYLOAD_SIZE:
            # Valida se os dados sao validos (nao e apenas linha flutuante em 0x00 ou 0xFF)
            if any(b != 0 for b in raw_data) and any(b != 0xFF for b in raw_data):
                sock.sendto(bytes(raw_data), (UDP_IP, UDP_PORT))
        
        # Leitura a cada 100ms
        time.sleep(0.1)

except KeyboardInterrupt:
    spi.close()
    print("\nEncerrado.")