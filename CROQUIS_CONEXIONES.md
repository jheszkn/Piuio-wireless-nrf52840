# Croquis de Conexiones — PIU Inalámbrico (2× Pro Micro nRF52840)

Sistema completo sin Raspberry Pi Pico:
- **Placa 1 (`pad_emisor.uf2`):** va en el **Pad** (10 entradas `1P + 2P` + botones `Service / Test` + tira de **16 LEDs WS2812B** en 1 solo cable).
- **Placa 2 (`picofx_usb_receptor.uf2`):** va conectada por **USB-C al PC Ubuntu** (emula `PicoFX 0547:1002` + entradas de cabina `Service / Test / Coin / Clear` + tira de **12 LEDs WS2812B** de Neón/Bass en `TX/1`).

---

## 1. Croquis visual de pines (Pro Micro nRF52840 / Nice!Nano)

### A. Lado PAD — `pad_emisor.uf2`
```text
                  +------[ USB-C ]------+
   WS2812B DIN <--| TX/1 (P0.06)   RAW  |--> (o 5V Powerbank por USB-C)
  (NO USAR SPI)   | RX/0 (P0.08)   GND  |--- Masa común (Botones + WS2812B)
                  | GND            RST  |
                  | GND            VCC  |
  1P UL (Switch)->| 2  (P0.17)      A3  |<- 2P DR (Switch)
  1P UR (Switch)->| 3  (P0.20)      A2  |<- 2P DL (Switch)
  1P CN (Switch)->| 4  (P0.22)      A1  |   (Libre)
  1P DL (Switch)->| 5  (P0.24)      A0  |   (Libre)
  1P DR (Switch)->| 6  (P1.00)      15  |   (Libre)
  2P UL (Switch)->| 7  (P0.11)      14  |   (NO USAR - SPI MISO interno)
  2P UR (Switch)->| 8  (P1.04)      16  |<- TEST (Botón a GND)
  2P CN (Switch)->| 9  (P1.06)      10  |<- SERVICE (Botón a GND)
                  +---------------------+
```

#### Tira WS2812B en Emisor (16 LEDs encadenados en `TX/1`)
- **Alimentación de la tira:** **`+5V`** directo desde la fuente/powerbank (NO desde el pin `VCC`/`3.3V` de la placa).
- **Masa:** **`GND`** de la tira unido al **`GND`** de la Pro Micro emisor.
- **Datos:** **`TX / 1` (`P0.06`)** → **`DIN`** de la tira.
- **Orden de LEDs (16 en total):**
  - `LED 0`: **1P UL** (Rojo)
  - `LED 1`: **1P UR** (Rojo)
  - `LED 2`: **1P CN** (Amarillo)
  - `LED 3`: **1P DL** (Azul)
  - `LED 4`: **1P DR** (Azul)
  - `LED 5`: **2P UL** (Rojo)
  - `LED 6`: **2P UR** (Rojo)
  - `LED 7`: **2P CN** (Amarillo)
  - `LED 8`: **2P DL** (Azul)
  - `LED 9`: **2P DR** (Azul)
  - `LED 10–15`: **Neón / Bass** (6 LEDs, Morado/Neón)

---

### B. Lado PC / Cabina — `picofx_usb_receptor.uf2`
```text
                  +------[ USB-C ]------+  <-- Directo al PC Ubuntu (0547:1002)
   WS2812B DIN <--| TX/1 (P0.06)    RAW |
  (NO USAR SPI)   | RX/0 (P0.08)    GND |--- Masa común (Botones + WS2812B)
                  | GND             RST |
                  | GND             VCC |
  SERVICE (Btn) ->| 2  (P0.17)       A3 |
  TEST    (Btn) ->| 3  (P0.20)       A2 |--> Halo R2 (3.3V opcional)
  COIN    (Btn) ->| 4  (P0.22)       A1 |
  CLEAR   (Btn) ->| 5  (P0.24)       A0 |
  Bass    (Out) <-| 6  (P1.00)       15 |
  Halo L1 (Out) <-| 7  (P0.11)       14 |   (NO USAR - SPI MISO interno)
  Halo L2 (Out) <-| 8  (P1.04)       16 |
  Halo R1 (Out) <-| 9  (P1.06)       10 |
                  +---------------------+
```

#### Tira WS2812B en Receptor / PicoFX (12 LEDs encadenados en `TX/1`)
- **Alimentación de la tira:** **`+5V`** (puedes tomar `+5V` desde el pin **`RAW`** si la placa está alimentada por USB-C, o desde fuente externa de 5V; **no** usar `VCC` de 3.3V).
- **Masa:** **`GND`** de la tira unido al **`GND`** de la Pro Micro receptor.
- **Datos:** **`TX / 1` (`P0.06`)** → **`DIN`** de la tira.
- **Orden de LEDs (12 en total — Neón/Bass `out[1]` bit `2`, 4 grupos × 3 LEDs con colores aleatorios: morado, cian, naranja, rosa, rojo):**
  - `LED 0–11`: **Neón / Bass** (se encienden los 12 LEDs al ritmo del Neón, cambiando de color aleatorio en cada pulso)

#### Botones de Servicio / Test (mismo mapeo que PicoFX)
- Todos los botones llevan **`INPUT_PULLUP` interno**: un cable del pulsador a **`GND`** y el otro a su pin:
  - **En Receptor (`picofx_usb_receptor`):** `2` (**Service**), `3` (**Test**), `4` (**Coin**), `5` (**Clear**).
  - **En Emisor (`pad_emisor`):** `10` (**Service**), `16` (**Test**) — funcionan en paralelo con los del receptor.
