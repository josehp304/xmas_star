# Raspberry Pi Pico W

PlatformIO project for the Raspberry Pi Pico W using the Arduino-Pico framework.
The firmware cycles through 12 WS2812B animations built for the five-point star:
shooting star, arm chase, tip glow, center burst, inward collapse, lightning,
candy cane race, arm rainbow, ember rise, mirror pairs, heartbeat, and candle glow.
Each pattern runs for 10 seconds.

The sketch is configured for 89 LEDs on GP16 with `NEO_GBR` color order.
The `SEGMENTS` table in `src/main.cpp` maps the strip onto the star: each
edge's LED count and direction. Edit it if your arm counts or wiring differ.

## Build and upload

Open this folder in VS Code with the PlatformIO extension, or run:

```sh
pio run
pio run --target upload
pio device monitor
```

To upload over USB, hold **BOOTSEL** while connecting the Pico W, then start the upload.
