# Bootloader 

## Build

The project requires `secrets.h` file in `Inc/` directory. This file is already added to `.gitgnore`.

### Wifi connection setup

In `Inc/secrets.h` add following and substitute string values with actual values:

```c
#define WIFI_NAME "WIFI_NAME"
#define WIFI_PASSWORD "PASSWORD"
```

### OTA server setup

In `Inc/secrets.h` add following and substitute string values with actual values:

```c
// ipv4 address of ota server
#define OTA_SERVER_IP "127.0.0.1"
#define OTA_SERVER_PORT "8080"
```


