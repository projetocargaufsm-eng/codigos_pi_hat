import spidev
import struct
import time
import sys

spi = spidev.SpiDev()
spi.open(0, 0)
spi.max_speed_hz = 500000
spi.mode = 0

PAYLOAD_SIZE = 9
last_status = None  # Guarda o último status impresso

try:
    while True:
        data = spi.readbytes(PAYLOAD_SIZE)
        
        if len(data) == PAYLOAD_SIZE:
            timestamp_ms, raw_value, status = struct.unpack("<IiB", bytes(data))
            
            if status == 1:
                print(f"R,{timestamp_ms},{raw_value},{status}", flush=True)
                last_status = 1
            else:
                # Imprime a mensagem de erro apenas na transição de estado para evitar o flood
                if last_status != 0:
                    print(f"E,timeout_hx711", flush=True)
                    last_status = 0
        
        time.sleep(0.01)

except KeyboardInterrupt:
    spi.close()
    sys.exit(0)