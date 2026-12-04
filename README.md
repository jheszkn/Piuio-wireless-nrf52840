# PIU Wireless PicoFX (2× Pro Micro nRF52840 + ESB 2 Mbps + WS2812B)

Puente inalámbrico de ultra baja latencia para **Pump It Up (PIUIO)** desarrollado a partir de **PicoFX** usando **nRF Connect SDK `v2.9.1` (Zephyr + Nordic ESB a 2 Mbps)**.

> **Latencia aérea:** ~`0.25 – 0.4 ms` (canal RF `80` / `2480 MHz`, escaneo del pad a **5000 Hz** con anti-rebote de `500 µs`).

<!-- Espacio para añadir tus imágenes en docs/images/ -->
<!-- ![Arquitectura del sistema](docs/images/arquitectura.png) -->
<!-- ![Montaje Pad y LEDs](docs/images/montaje_pad.jpg) -->

---

## Evolución desde PicoFX

1. **Origen — PicoFX cableada:** emulación de `PIUIO (0547:1002)` en Raspberry Pi Pico conectada por cable hasta el pad.
2. **Fase 1 — Puente inalámbrico GPIO (`picofx_receptor`):** enlace radio ESB a 2 Mbps entre el pad y una PicoFX física.
3. **Fase 2 — Emulación USB nativa sin Raspberry Pi Pico (`picofx_usb_receptor`):** el receptor nRF52840 emula directamente `VID 0x0547 : PID 0x1002` (`0x40`/`0xC0` `0xAE`), compatible con `piuio.ko` y `ptapi-io-piuio-real.so`. El sistema completo se reduce a **2 placas Pro Micro nRF52840**.
4. **Fase 3 — Iluminación WS2812B bidireccional + controles completos:**
   - Retorno de luces dentro del **ACK de ESB** sin penalizar la latencia de las flechas.
   - **Emisor (`pad_emisor`):** 10 flechas (`1P + 2P`), botones **`Service` (`10`)** y **`Test` (`16`)**, y tira **WS2812B de 16 LEDs** (`10` flechas + `6` Neón) en `TX/1`.
   - **Receptor (`picofx_usb_receptor`):** entradas de cabina (`Service`, `Test`, `Coin`, `Clear`), salidas 3.3V (`Bass`, `Halo L1/L2/R1/R2`) y tira **WS2812B de 12 LEDs** de Neón/Bass en `TX/1` con cambio automático a colores aleatorios (morado, cian, naranja, rosa, rojo).
5. **Fase 4 — Respaldo minimalista (`respaldo/sin_leds/`):** firmware alternativo compilado solo para botones (sin driver SPI/WS2812B).

---

## Estructura y binarios listos para flashear

- [`pad_emisor.uf2`](pad_emisor.uf2) — Firmware del Pad (con 16 LEDs WS2812B + `Service`/`Test`).
- [`picofx_usb_receptor.uf2`](picofx_usb_receptor.uf2) — Firmware Receptor USB `0547:1002` (con 12 LEDs Neón aleatorios).
- [`respaldo/con_leds/`](respaldo/con_leds/) — Copia completa (código fuente + `.uf2`) con LEDs.
- [`respaldo/sin_leds/`](respaldo/sin_leds/) — Copia completa (código fuente + `.uf2`) **solo botones** sin LEDs.
- [`CROQUIS_CONEXIONES.md`](CROQUIS_CONEXIONES.md) — Diagrama pin a pin, alimentación y orden de LEDs.
- [`HANDOFF_PROYECTO_GITHUB.md`](HANDOFF_PROYECTO_GITHUB.md) — Referencia técnica y comando de compilación con Docker (`ncs_ws`).

---

## Cómo flashear (UF2)

1. Conecta la **Pro Micro nRF52840** por USB-C al PC.
2. Haz **doble toque rápido** entre **`RST` y `GND`** para abrir la unidad **`NICENANO`**.
3. Copia **`pad_emisor.uf2`** en la placa del pad y **`picofx_usb_receptor.uf2`** en la placa del PC (`sync` en Linux).

---

## Resumen rápido de pines

### Emisor (`pad_emisor.uf2`)
- **1P (`INPUT_PULLUP` a `GND`):** `2` (UL), `3` (UR), `4` (CN), `5` (DL), `6` (DR)
- **2P (`INPUT_PULLUP` a `GND`):** `7` (UL), `8` (UR), `9` (CN), `A2` (DL), `A3` (DR)
- **Cabina en pad:** `10` (**Service**), `16` (**Test**)
- **WS2812B (16 LEDs):** `TX/1` (`P0.06`) → `DIN` (`+5V` directo de fuente/powerbank, `GND` común). Orden: `0–4` (1P), `5–9` (2P), `10–15` (6 Neón). *(No usar `RX/0` ni `14`)*.

### Receptor USB (`picofx_usb_receptor.uf2`)
- **Cabina (`INPUT_PULLUP` a `GND`):** `2` (Service), `3` (Test), `4` (Coin), `5` (Clear)
- **WS2812B (12 LEDs Neón):** `TX/1` (`P0.06`) → `DIN` (`+5V` desde `RAW`, `GND` común). Orden: `0–11` (4 grupos × 3 LEDs en colores aleatorios). *(No usar `RX/0` ni `14`)*.
- **Salidas GPIO 3.3V opcionales:** `6` (Bass), `7` (Halo L1), `8` (Halo L2), `9` (Halo R1), `A2` (Halo R2).
