# Guía para Publicar el Proyecto en GitHub

Esta guía resume cómo presentar el proyecto en un repositorio de GitHub destacando su evolución desde **PicoFX**, las mejoras implementadas y los comandos exactos para subirlo.

---

## 1. Descripción recomendada para el repositorio (README / About)

**Título sugerido:** `PIU Wireless PicoFX (nRF52840 ESB 2 Mbps + WS2812B)`

**Resumen corto (About):**
> Evolución inalámbrica de PicoFX usando 2× Pro Micro nRF52840 (Zephyr + ESB 2 Mbps). Emula nativamente PIUIO (`0547:1002`) por USB sin Raspberry Pi Pico, con escaneo a 5000 Hz, botones Service/Test en el pad e iluminación WS2812B bidireccional.

---

## 2. Evolución y mejoras desarrolladas desde PicoFX

1. **Punto de partida — PicoFX original (Raspberry Pi Pico cableada):**
   - Emulaba el hardware PIUIO (`VID 0x0547 : PID 0x1002`) por USB usando una Raspberry Pi Pico, requiriendo cableado físico desde el PC hasta el pad y la cabina.

2. **Fase 1 — Puente inalámbrico ESB a 2 Mbps (`picofx_receptor`):**
   - Se sustituyó el cable del pad por un enlace propietario **Nordic ESB a 2 Mbps** en el canal 80 (`2480 MHz`, por encima de los canales Wi-Fi principales), con escaneo a **5000 Hz** (`200 µs`), anti-rebote de `500 µs` y *failsafe* automático a los `500 ms`.

3. **Fase 2 — Eliminación de la Raspberry Pi Pico (`picofx_usb_receptor`):**
   - El receptor nRF52840 pasó a emular directamente el dispositivo USB **PIUIO (`0547:1002`)** con el stack USB de Zephyr (`0xC0/0xAE` IN y `0x40/0xAE` OUT), reduciendo el sistema completo a **solo 2 placas Pro Micro nRF52840**.

4. **Fase 3 — Luces WS2812B bidireccionales por ACK y controles completos en el pad:**
   - **Retorno de lámparas en tiempo real:** el receptor reenvía el estado de luces de `1P`, `2P` y `Neón/Bass` dentro del propio paquete **ACK de ESB**, sin añadir latencia al envío de flechas.
   - **Emisor (`pad_emisor`):**
     - 10 entradas de flechas (`1P` + `2P`) + botones **`Service` (`10`)** y **`Test` (`16`)** integrados en la misma máscara de 16 bits.
     - Tira **WS2812B de 16 LEDs** en un único pin (`TX/1`, SPI + EasyDMA): 1 LED por flecha (`1P`/`2P`) + 6 LEDs de Neón.
   - **Receptor (`picofx_usb_receptor`):**
     - Entradas de cabina (`Service`, `Test`, `Coin`, `Clear`) combinadas en paralelo con las del emisor, más salidas GPIO 3.3V (`Bass`, `Halo L1/L2/R1/R2`).
     - Tira **WS2812B de 12 LEDs** en `TX/1` sincronizada con el Neón/Bass y cambio automático a colores aleatorios (morado, cian, naranja, rosa y rojo) en cada pulso.

5. **Fase 4 — Firmware alternativo de respaldo (`respaldo/sin_leds/`):**
   - Variante compilada y separada sin driver SPI/WS2812B para operar únicamente con botones en caso de emergencia o pruebas minimalistas.

---

## 3. Estructura del repositorio

```text
nrf_esb_picofx/
├── common/
│   └── pad_protocol.h          # Protocolo ESB, mapa de pines y constantes LED
├── pad_emisor/                 # Firmware del Pad (con WS2812B + Service/Test)
├── picofx_usb_receptor/        # Firmware Receptor USB 0547:1002 (con 12 LEDs Neón)
├── picofx_receptor/            # Firmware puente GPIO clásico hacia PicoFX física
├── respaldo/
│   ├── con_leds/               # Copia completa (código + .uf2) versión con LEDs
│   └── sin_leds/               # Copia completa (código + .uf2) solo botones
├── CROQUIS_CONEXIONES.md       # Diagrama pin a pin y orden de LEDs
├── HANDOFF_PROYECTO_GITHUB.md  # Referencia técnica y comando de compilación Docker
└── README.md                   # Guía rápida de uso y flasheo
```

---

## 4. Comandos para subirlo a GitHub

1. Crea un `.gitignore` para evitar subir archivos temporales de compilación si los hubiera:
   ```bash
   cat << 'EOF' > .gitignore
   build/
   *.log
   .DS_Store
   ._.DS_Store
   EOF
   ```

2. Inicializa Git, haz el primer *commit* y súbelo a tu repositorio de GitHub (cambia `TU_USUARIO/TU_REPO` por el tuyo):
   ```bash
   git init
   git branch -M main
   git add .
   git commit -m "feat: PIU wireless PicoFX (nRF52840 ESB 2Mbps + WS2812B + backup sin LEDs)"
   git remote add origin https://github.com/TU_USUARIO/TU_REPO.git
   git push -u origin main
   ```

*(Consejo: en GitHub puedes además crear un **Release `v1.0`** adjuntando directamente los archivos `.uf2` de `respaldo/con_leds/` y `respaldo/sin_leds/` para que cualquiera pueda descargarlos y flashearlos sin compilar).*
