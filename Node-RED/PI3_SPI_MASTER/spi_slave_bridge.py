import socket
import spidev
import time

# Configuracao SPI Slave
spi = spidev.SpiDev()
spi.open(0, 0)
spi.max_speed_hz = 500000
spi.mode = 0

# Socket UDP
UDP_IP = "127.0.0.1"
UDP_PORT = 5005
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

PAYLOAD_SIZE = 9  # 4 bytes (timestamp) + 4 bytes (raw_value) + 1 byte (status)

try:
    while True:
        # Le a quantidade exata de bytes da struct
        raw_data = spi.readbytes(PAYLOAD_SIZE)
        
        if raw_data and len(raw_data) == PAYLOAD_SIZE:
            # Verifica se o buffer nao é composto apenas por 0x00 ou 0xFF (linha flutuante/ociosa)
            if any(b != 0 for b in raw_data) and any(b != 0xFF for b in raw_data):
                # O status do seu struct é o ultimo byte (index 8)
                status_byte = raw_data[8]
                
                # Envia via UDP apenas se o status for valido (ex: status == 1)
                #if status_byte == 1:
                    

        # Pequena pausa para sincronizar com o envio de 100ms do ESP32
        sock.sendto(bytes(raw_data), (UDP_IP, UDP_PORT))
        time.sleep(0.02)

except KeyboardInterrupt:
    spi.close()