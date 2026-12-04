# PIU Wireless PicoFX (2× Pro Micro nRF52840 + ESB 2 Mbps + WS2812B)

Documento técnico de referencia y *handoff* del proyecto para continuar el desarrollo, pasárselo a otra IA o prepararlo para publicar en GitHub.

---

## 1. Objetivo y arquitectura

Reemplazar la **PicoFX** (Raspberry Pi Pico) y el cableado del pad por un puente inalámbrico de ultra baja latencia usando **solo 2 placas Pro Micro nRF52840 (Nice!Nano)**:

1. **Emisor en el Pad (`pad_emisor.uf2`):**
   - Escanea **10 entradas digitales** (`1P + 2P`, `GPIO_INPUT | GPIO_PULL_UP`) a **~5000 Hz** (`200 µs`) con anti-rebote de **`500 µs`**.
   - Envía el estado por radio **ESB a 2 Mbps** (canal RF `80` / `2480 MHz`, *heartbeat* cada `20 ms`, 3 reintentos cada `600 µs`).
   - Recibe el estado de las luces dentro del **paquete ACK de ESB** y controla una tira de **28 LEDs WS2812B** en un solo pin (`TX/1` = `P0.06`) mediante **SPI + EasyDMA** (`worldsemi,ws2812-spi` a 4 MHz).
   - USB desactivado (`CONFIG_USB_DEVICE_STACK=n`); solo requiere alimentación (powerbank / USB-C / batería LiPo).

2. **Receptor USB en el PC (`picofx_usb_receptor.uf2`):**
   - Se conecta directo por **USB-C al PC Ubuntu** y emula nativamente una **PicoFX / PIUIO (`VID 0x0547 : PID 0x1002`)** con el stack USB de Zephyr (interfaz 0, clase vendor `0xFF`, sin endpoints extra).
   - Atiende peticiones de control en EP0:
     - **`0xC0 / 0xAE` (IN, 8 bytes):** devuelve entradas activo-bajo (`0` = pulsado, `1` = suelto).
     - **`0x40 / 0xAE` (OUT, 8 bytes):** recibe estados de lámparas de `1P`, `2P` y cabina, y los reenvía al emisor en el ACK de ESB.
     - **`0xC0 / 0xAF` (IN, 8 bytes — diagnóstico temporal):** devuelve `[clk_err, esb_err, rx_count_lo, rx_count_hi, RADIO->STATE, RADIO->FREQUENCY, HFCLK_SRC, HFCLK_RUN]`.
   - Incluye **failsafe a los `500 ms`**: si se apaga el pad o se pierde cobertura, libera todas las flechas (`0xFF`) automáticamente.
   - Lee botones locales de cabina (`Service`, `Test`, `Coin`, `Clear`) y expone salidas opcionales (`Bass`, `Halo L1/L2/R1/R2`).

*(Nota: en la carpeta también se conserva `picofx_receptor/` como versión alternativa por GPIO hacia una PicoFX física).*

---

## 2. Estructura de archivos

Ruta del proyecto: `/media/h/disk500/proyectos/PIU/nrf_esb_picofx/`

- `common/pad_protocol.h`: canal ESB (`80`), tiempos (`20 ms`, `500 ms`, `500 µs`), estructuras `pad_packet` y `pad_ack_packet`, mapa de 10 pines `PAD_PINS[]` y constantes WS2812B (`2` LEDs × `10` flechas + `8` LEDs Neón = `28`).
- `pad_emisor/`:
  - `src/main.c`: escaneo 5000 Hz, ESB PTX, recepción de luces por ACK, driver `led_strip` (WS2812B), parpadeo de LED azul (`P0.15`) en `ESB_EVENT_TX_SUCCESS`.
  - `prj.conf`: `CONFIG_ESB=y`, `CONFIG_SPI=y`, `CONFIG_LED_STRIP=y`, `CONFIG_FLASH_LOAD_OFFSET=0x1000`, `CONFIG_USE_DT_CODE_PARTITION=n`.
  - `app.overlay`: `spi1` (`worldsemi,ws2812-spi`, `MOSI = P0.06`, `SCK = P0.08`, `MISO = P1.11`, `chain-length = 28`).
- `picofx_usb_receptor/`:
  - `src/main.c`: dispositivo USB `0547:1002`, ESB PRX + ACK payload, entradas/salidas de cabina, parpadeo LED (`P0.15`) cada `500 ms`.
  - `prj.conf`: `CONFIG_USB_DEVICE_STACK=y`, `VID=0x0547`, `PID=0x1002`, `CONFIG_USB_COMPOSITE_DEVICE=n`, `CONFIG_USB_CDC_ACM=n`, `CONFIG_FLASH_LOAD_OFFSET=0x1000`, `CONFIG_USE_DT_CODE_PARTITION=n`.
  - `app.overlay`: deshabilita `qspi`, `i2c0`, `spi1`, `uart0`, `cdc_acm_uart0`.
- `pad_emisor.uf2` y `picofx_usb_receptor.uf2`: binarios compilados listos para flashear.
- `README.md` y `CROQUIS_CONEXIONES.md`: guías de flasheo y croquis pin a pin.

---

## 3. SDK y entorno de compilación exacto

- **Toolchain / SDK:** Docker `ghcr.io/nrfconnect/sdk-nrf-toolchain:v2.9.1` con el volumen persistente `ncs_ws:/ncs` (nRF Connect SDK `v2.9.1` / Zephyr `3.7.99`).
- **Placa destino en `west`:** `adafruit_feather_nrf52840/nrf52840/uf2` con `--no-sysbuild`.
- **Detalle crítico del bootloader UF2 (Nice!Nano `0.6.0` y `0.9.2`):**
  - Ambos bootloaders reportan `SoftDevice: not found` en `INFO_UF2.TXT`.
  - Por ello la aplicación **debe** compilarse con **`CONFIG_USE_DT_CODE_PARTITION=n`** y **`CONFIG_FLASH_LOAD_OFFSET=0x1000`** (si se deja en `0x0` o `0x26000`, no arranca).
- **Detalle crítico de relojes (`HFCLK`) en Zephyr:**
  - Tras `usb_enable(NULL)` en el receptor (y en `pad_emisor` con `SERIAL=n`), `onoff_request(CLOCK_CONTROL_NRF_SUBSYS_HF)` puede quedarse esperando en `sys_notify_fetch_result`. Por eso `clocks_start()` incluye un timeout de `100 ms` y arranque directo por registro (`NRF_CLOCK->TASKS_HFCLKSTART = 1`) si hace falta.

### Comando para recompilar ambos `.uf2`
```bash
docker run --rm \
  -v ncs_ws:/ncs \
  -v /media/h/disk500/proyectos/PIU/nrf_esb_picofx:/work \
  --entrypoint /bin/bash \
  ghcr.io/nrfconnect/sdk-nrf-toolchain:v2.9.1 \
  -c 'source /opt/ncs/toolchains/c5e18db63e/environment.json 2>/dev/null || true
export ZEPHYR_BASE=/ncs/zephyr
export PATH="/opt/ncs/toolchains/c5e18db63e/usr/bin:/opt/ncs/toolchains/c5e18db63e/usr/local/bin:$PATH"
cd /ncs
west build --no-sysbuild -b adafruit_feather_nrf52840/nrf52840/uf2 -d /tmp/build_tx /work/pad_emisor && \
cp /tmp/build_tx/zephyr/zephyr.uf2 /work/pad_emisor.uf2 && \
west build --no-sysbuild -b adafruit_feather_nrf52840/nrf52840/uf2 -d /tmp/build_usb_rx /work/picofx_usb_receptor && \
cp /tmp/build_usb_rx/zephyr/zephyr.uf2 /work/picofx_usb_receptor.uf2 && \
chown $(id -u):$(id -g) /work/pad_emisor.uf2 /work/picofx_usb_receptor.uf2'
```

### Flasheo (UF2)
- Doble toque rápido `RST` + `GND` → aparece unidad `NICENANO`.
- En Linux: montar y copiar el `.uf2` + `sync`.
- En macOS: evitar Finder (da error `-36` por atributos extendidos); usar `cat archivo.uf2 > /Volumes/NICENANO/fw.uf2`.

---

## 4. Mapeo de pines y protocolo PIUIO

### Pad Emisor (`pad_emisor.uf2`)
- **10 entradas (`INPUT_PULLUP` a `GND`):**
  - `1P`: `2` (`P0.17` UL), `3` (`P0.20` UR), `4` (`P0.22` CN), `5` (`P0.24` DL), `6` (`P1.00` DR) → `Byte 0` bits `0..4`
  - `2P`: `7` (`P0.11` UL), `8` (`P1.04` UR), `9` (`P1.06` CN), `A2` (`P0.29` DL), `A3` (`P0.31` DR) → `Byte 2` bits `0..4`
- **Luces WS2812B (28 LEDs en 1 cable):**
  - `TX/1` (`P0.06`) → `DIN` de la tira (`+5V` directo a fuente/powerbank, `GND` común).
  - `RX/0` (`P0.08`) y `14` (`P1.11`) reservados internamente para `SPI1` (no conectar).
  - Orden: `0..9` = 1P (2×5), `10..19` = 2P (2×5), `20..27` = Bass/Neón (8 LEDs).

### Receptor USB (`picofx_usb_receptor.uf2`)
- **Entradas cabina (`INPUT_PULLUP` a `GND`):** `2` Service (`Byte 1` bit 1), `3` Test (`Byte 1` bit 6), `4` Coin (`Byte 1` bit 2), `5` Clear (`Byte 1` bit 7).
- **Salidas cabina opcionales (3.3V):** `6` Bass, `7` Halo L1, `8` Halo L2, `9` Halo R1, `A2` Halo R2.

---

## 5. Estado de verificación y pendientes

### Verificado en hardware real
- Detección USB en Ubuntu como `0547:1002 Anchor Chips, Inc. Python2 WDM Encoder`.
- Test de estrés por `usbdevfs` (500 ciclos `OUT 0x40/0xAE` + `IN 0xC0/0xAE`, timeout `200 ms`): **0 errores, 0 timeouts**.
- Test con binario real de Pumptools (`/media/h/disk500/proyectos/PIU/PIU/Exceed2_PC/ptapi-io-piuio-test` + `/media/h/disk500/proyectos/PIU/zero_ok1/ptapi-io-piuio-real.so`): conectado y leyendo frames continuamente sin errores.
- Enlace ESB 2 Mbps a `2480 MHz` activo (`rx_count` continuo a 50 Hz en reposo, sin pérdidas) y lectura inalámbrica en vivo de `1P` (`2..6`) y `2P UL` (`7`) puenteando a `GND`.

### Pendiente de prueba física / publicación
1. Conectar físicamente la tira **WS2812B** (28 LEDs) en `TX/1` y verificar iluminación en partida real (Exceed 2 / Zero / Prime 2 / MK3 con `piuio.ko`).
2. Probar físicamente los pines `8, 9, A2, A3` (`2P`) y los botones `Test`/`Service`/`Coin`/`Clear` (`2..5` en el receptor).
3. *(Opcional para release en GitHub)*: retirar el comando de diagnóstico `0xAF` y el parpadeo de depuración si se desea un firmware final minimalista, y añadir licencia + esquema visual en `README.md`.
4. *(Hardware aparte)*: recuperar el bootloader de la tercera placa nRF52840 defectuosa mediante SWD (`SWDIO`/`SWCLK` usando una RPi Pico como Picoprobe o ST-Link/J-Link).
