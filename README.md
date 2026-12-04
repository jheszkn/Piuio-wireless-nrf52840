# PIUIO Wireless nRF52840 (ESB 2 Mbps + WS2812B)

Puente inalámbrico de ultra baja latencia para cabinas/pads de **Pump It Up (PIUIO)** usando **2 placas Pro Micro nRF52840 (Nice!Nano)** con **nRF Connect SDK `v2.9.1` (Zephyr + Nordic ESB a 2 Mbps)**.

> **Latencia aérea:** ~`0.25 – 0.4 ms` (canal RF `80` / `2480 MHz`, escaneo del pad a **5000 Hz** con anti-rebote de `500 µs` y *failsafe* a `500 ms`).

![Portada PIUIO Wireless nRF52840](docs/images/portada.jpg)

---

## Créditos y referencia a PicoFX

Este proyecto parte de la idea, el mapeo de pines y la compatibilidad USB del ecosistema **PicoFX** sobre Raspberry Pi Pico:
- **PicoFX (por dj505):** [github.com/dj505/PicoFX](https://github.com/dj505/PicoFX)
- **piuio-pico (48productions):** [github.com/48productions/piuio-pico](https://github.com/48productions/piuio-pico)

Todo el firmware en C/Zephyr de este repositorio ha sido escrito desde cero para **nRF52840**, manteniendo el mismo protocolo USB de compatibilidad (`VID 0x0547 : PID 0x1002`) para funcionar sin cambios con `piuio.ko` y `ptapi-io-piuio`.

Desarrollado y asistido con **Antigravity CLI** y **Gemini 4 Hydrogen**.

---

## Evolución y mejoras desde PicoFX

1. **Origen — PicoFX cableada:** emulación PIUIO sobre Raspberry Pi Pico conectada por cable hasta el pad.
2. **Fase 1 — Puente inalámbrico GPIO (`picofx_receptor`):** enlace radio Nordic ESB a 2 Mbps entre el pad y una PicoFX física.
3. **Fase 2 — Emulación USB nativa sin Raspberry Pi Pico (`picofx_usb_receptor`):** el receptor nRF52840 emula directamente el dispositivo USB (`0x40`/`0xC0` `0xAE`), reduciendo el sistema completo a **2 placas Pro Micro nRF52840**.
4. **Fase 3 — Iluminación WS2812B bidireccional + controles en el pad:**
   - Retorno de luces dentro del **ACK de ESB** sin añadir latencia al envío de flechas.
   - **Emisor (`pad_emisor`):** 10 flechas (`1P + 2P`), botones **`Service` (`10`)** y **`Test` (`16`)**, y tira **WS2812B de 16 LEDs** (`10` flechas + `6` Neón) en `TX/1`.
   - **Receptor (`picofx_usb_receptor`):** entradas de cabina (`Service`, `Test`, `Coin`, `Clear`), salidas GPIO 3.3V (`Bass`, `Halo L1/L2/R1/R2`) y tira **WS2812B de 12 LEDs** de Neón/Bass en `TX/1` con cambio automático a colores aleatorios (morado, cian, naranja, rosa, rojo).
5. **Fase 4 — Firmware alternativo de respaldo (`respaldo/sin_leds/`):** variante compilada solo para botones (sin driver SPI/WS2812B).

![Arquitectura inalámbrica ESB 2 Mbps](docs/images/esquema.jpg)

---

## Versiones de firmware disponibles (listas para instalar)

Elige la versión que mejor se adapte a tu montaje:

| Versión | Archivos `.uf2` | Qué incluye |
| :--- | :--- | :--- |
| **1. Con LEDs WS2812B** *(Principal / Recomendada)* | [`pad_emisor.uf2`](pad_emisor.uf2)<br>[`picofx_usb_receptor.uf2`](picofx_usb_receptor.uf2)<br>*(Copia en [`respaldo/con_leds/`](respaldo/con_leds/))* | **Emisor:** 10 flechas + Service (`10`) / Test (`16`) + 16 LEDs WS2812B.<br>**Receptor USB:** `0547:1002` + botones cabina + 12 LEDs Neón aleatorios + salidas 3.3V. |
| **2. Sin LEDs — Respaldo solo botones** | [`respaldo/sin_leds/pad_emisor_sin_leds.uf2`](respaldo/sin_leds/pad_emisor_sin_leds.uf2)<br>[`respaldo/sin_leds/picofx_usb_receptor_sin_leds.uf2`](respaldo/sin_leds/picofx_usb_receptor_sin_leds.uf2) | **Emisor y Receptor:** únicamente entradas de flechas y botones de cabina (sin SPI ni WS2812B). Ideal como respaldo de emergencia. |
| **3. Puente GPIO hacia PicoFX física** *(Modo clásico)* | [`pad_emisor.uf2`](pad_emisor.uf2)<br>[`picofx_receptor.uf2`](picofx_receptor.uf2) | **Receptor GPIO:** pensado para cablear los 10 pines de salida (`PAD_PINS`) hacia una Raspberry Pi Pico / PicoFX física. |

---

## Cómo instalar (UF2, sin programas ni drivers)

1. Conecta la **Pro Micro nRF52840** por USB-C al PC.
2. Haz **doble toque rápido** entre **`RST` y `GND`** para abrir la unidad **`NICENANO`**.
3. Copia el `.uf2` elegido en esa unidad (en Linux ejecuta `sync` tras copiar). La placa se reinicia sola en 1 segundo.

---

## Resumen rápido de pines

![Esquema de pines Pro Micro nRF52840](docs/images/pines.jpg)

### Emisor (`pad_emisor`)
- **1P (`INPUT_PULLUP` a `GND`):** `2` (UL), `3` (UR), `4` (CN), `5` (DL), `6` (DR)
- **2P (`INPUT_PULLUP` a `GND`):** `7` (UL), `8` (UR), `9` (CN), `A2` (DL), `A3` (DR)
- **Cabina en pad:** `10` (**Service**), `16` (**Test**)
- **WS2812B (16 LEDs):** `TX/1` (`P0.06`) → `DIN` (`+5V` directo de fuente/powerbank, `GND` común). Orden: `0–4` (1P), `5–9` (2P), `10–15` (6 Neón). *(No usar `RX/0` ni `14`)*.

### Receptor USB (`picofx_usb_receptor`)
- **Cabina (`INPUT_PULLUP` a `GND`):** `2` (Service), `3` (Test), `4` (Coin), `5` (Clear)
- **WS2812B (12 LEDs Neón):** `TX/1` (`P0.06`) → `DIN` (`+5V` desde `RAW`, `GND` común). Orden: `0–11` (4 grupos × 3 LEDs en colores aleatorios). *(No usar `RX/0` ni `14`)*.
- **Salidas GPIO 3.3V opcionales:** `6` (Bass), `7` (Halo L1), `8` (Halo L2), `9` (Halo R1), `A2` (Halo R2).

Consulta el esquema completo en [`CROQUIS_CONEXIONES.md`](CROQUIS_CONEXIONES.md) y los detalles de compilación en [`HANDOFF_PROYECTO_GITHUB.md`](HANDOFF_PROYECTO_GITHUB.md).

---

## Aviso legal / Disclaimer

Este proyecto se publica únicamente con fines **educativos, experimentales y de uso personal (DIY)**, sin ánimo de lucro.
- No está afiliado, patrocinado ni respaldado por **Andamiro Co., Ltd.** (*Pump It Up* / PIUIO), **Raspberry Pi** ni **Nordic Semiconductor**. Todas las marcas registradas pertenecen a sus respectivos propietarios.
- Este repositorio contiene exclusivamente firmware e instrucciones para hardware propio del usuario; **no incluye** software comercial, archivos de juego, ROMs ni activos protegidos por derechos de autor.
