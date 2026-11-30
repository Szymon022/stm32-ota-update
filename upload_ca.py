#!/usr/bin/env python3
"""
Usage: python provision_ca.py <port> <ca.crt> <client.crt> <client.key> [ca_index]
"""
import sys
import time

import serial

port, ca_path, cert_path, key_path, ssid, passwd = sys.argv[1:7]
index = sys.argv[7] if len(sys.argv) > 7 else "0"

print(f'ssid={ssid}, passwd={passwd}')

OK = b"\r\nOK\r\n"

def load_pem(path):
    data = open(path, "rb").read()
    if not data.endswith(b"\n"):
        data += b"\n"
    return data + b"\0"

ser = serial.Serial(port, 115200, timeout=3, rtscts=True)

def send_at_cmd(line, show=True):
    ser.reset_input_buffer()
    ser.write(line.encode() + b"\r\n")
    resp = ser.read_until(OK).decode(errors="replace")
    if show:
        print(resp.strip(), "\n")
    if "OK" not in resp:
        sys.exit(f"FAILED: {line}\n{resp}")
    return resp

def upload_pki(namespace, key_name, pem_bytes):
    ser.reset_input_buffer()
    ser.write(f'AT+SYSMFG=0,"{namespace}","{key_name}"\r\n'.encode())
    ser.read_until(b"\r\n")
    time.sleep(0.1)

    ser.reset_input_buffer()
    ser.write(f'AT+SYSMFG=2,"{namespace}","{key_name}",8,{len(pem_bytes)}\r\n'.encode())
    if b">" not in ser.read_until(b">"):
        sys.exit(f"No '>' prompt for {key_name}")
    ser.write(pem_bytes)
    resp = ser.read_until(OK).decode(errors="replace")
    if "OK" not in resp:
        sys.exit(f"Write failed for {key_name}:\n{resp}")
    print(f"Uploaded {namespace}/{key_name} ({len(pem_bytes)} bytes)")


send_at_cmd(f'AT+CWJAP="{ssid}","{passwd}"')
upload_pki("client_ca", f"client_ca.{index}", load_pem(ca_path))
upload_pki("client_cert", f"client_cert.{index}", load_pem(cert_path))
upload_pki("client_key", f"client_key.{index}", load_pem(key_path))

# make sure clock is sync on esp32 so certs are valid
send_at_cmd('AT+CIPSNTPCFG=1,1,"pool.ntp.org"')
for _ in range(10):
    t = send_at_cmd("AT+CIPSNTPTIME?", show=False)
    if "1970" not in t:
        print(t.strip())
        print("\nClock is set. Setup done.")
        break
    time.sleep(1)
else:
    print("WARNING: clock still at 1970 after 10 s. Is Wi-Fi connected?")
ser.close()
