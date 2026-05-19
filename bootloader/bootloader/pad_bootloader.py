import sys

if(len(sys.argv) != 2):
    raise AssertionError("pad_bootloader.py needs path argument to .bin file")


BOOTLOADER_PATH = sys.argv[1]
print(f"Adding padding to {BOOTLOADER_PATH}")
BOOTLOADER_SIZE = 0x8000

with open(BOOTLOADER_PATH, "rb") as file:
    binary_bytes = file.read()

bytes_to_pad = BOOTLOADER_SIZE - len(binary_bytes)
padding_bytes = bytes([0xff for _ in range(bytes_to_pad)])

with open(BOOTLOADER_PATH, "wb") as file:
    file.write(binary_bytes + padding_bytes)
