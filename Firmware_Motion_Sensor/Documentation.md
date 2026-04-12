# Motion Sensor LoRa TX - Firmware Documentation

## Hardware

| Component  | ESP32 Pin | Notes                          |
|------------|-----------|--------------------------------|
| PIR HC-SR501 data | D4  | Motion detection output       |
| RN2483 TX  | D18       | ESP32 UART2 RX                 |
| RN2483 RX  | D19       | ESP32 UART2 TX                 |
| RN2483 RST | D5        | Hardware reset line            |
| Output LED | D21       | Positive leg; active HIGH      |

---

## What the Firmware Does

### Startup (`setup`)

1. **LED** is configured as an output and held LOW (off).
2. **PIR sensor** is configured as an input with an interrupt on the **rising edge**. Using an interrupt instead of polling means the ESP32 does not have to continuously check the pin — it sleeps between events, saving battery.
3. **RN2483 reset** the reset pin is pulled LOW for 200 ms then HIGH so the radio module starts from a clean state.
4. **UART2** is opened at 57600 baud to communicate with the RN2483.
5. **Auto-baud** (`lora_autobaud`) — the RN2483 requires a special wake-up sequence (a `0x00` byte followed by `0x55`) before it will accept commands. The code loops, sending this sequence until the module responds with its firmware version string.
6. **Radio configuration** once the module is alive, `mac pause` suspends the LoRaWAN stack so the radio can be controlled directly in P2P (peer-to-peer) mode. The following radio parameters are then set:

   | Parameter | Value    | Meaning                              |
   |-----------|----------|--------------------------------------|
   | `mod`     | lora     | LoRa modulation                      |
   | `freq`    | 869100000 | 869.1 MHz carrier frequency         |
   | `pwr`     | 14       | 14 dBm TX power                      |
   | `sf`      | sf7      | Spreading factor 7 (fastest/shortest range) |
   | `rxbw`    | 125      | 125 kHz receive bandwidth            |
   | `bw`      | 125      | 125 kHz channel bandwidth            |
   | `cr`      | 4/5      | Coding rate 4/5                      |
   | `crc`     | on       | CRC error checking enabled           |
   | `prlen`   | 8        | 8-symbol preamble                    |
   | `sync`    | 12       | Sync word 0x12                       |
   | `wdt`     | 60000    | Watchdog timer 60 s                  |

   These settings must match the partner receiver exactly for the packets to be decoded.

---

### Motion Detection and Transmission (`loop`)

The main loop runs continuously and handles two events:

#### 1. New Motion Trigger
The PIR interrupt sets the global `motionFlag` to `true` and records the timestamp in `lastTrigger`.

When the loop sees `motionFlag`:
- **First trigger** (LED currently off): turns the LED on and calls `lora_send` to transmit the payload.
- **Continuous motion** (LED already on): resets the `lastTrigger` timer so the LED stays on, but does **not** retransmit. This protects the 1% LoRa duty-cycle limit - sending a packet on every re-trigger while someone is walking past could violate it.

#### 2. LED Timeout
If the LED is on and no new motion trigger has arrived within **5 seconds** (`MOTION_TIMEOUT_MS`), the LED turns off. This provides visual feedback that the sensor considers motion to have stopped.

---

### LoRa Transmission (`lora_send`)

The payload sent over LoRa is the ASCII string `"Motion Detected\r"` encoded as a hex string:

```
4D6F74696F6E2044657465637465640D
```

This hex string is passed directly to the RN2483 `radio tx` command. The module returns two responses:
1. `ok` the command was accepted.
2. `radio_tx_ok` the transmission completed successfully on air.

Both responses are printed to the USB serial monitor for debugging.

---

## Serial Monitor Output

Connect at **115200 baud** to see live output:

```
=== Motion Sensor LoRa TX ===
Auto-baud RN2483...
Auto-baud OK: RN2483 1.0.5 ...
[CMD] mac pause
  >> 4294967245
[CMD] radio set mod lora
  >> ok
...
Setup complete. Waiting for motion...
MOTION DETECTED — LED on, transmitting...
[TX r1] ok
[TX r2] radio_tx_ok
Motion stopped — LED off
```
