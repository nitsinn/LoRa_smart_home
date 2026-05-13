/*
 * Motion Sensor LoRa TX
 * ESP32 + PIR HC-SR501 + RN2483 + LED
 *
 * Pin assignments (per Documentation.md):
 *   PIR Data      -> D4
 *   RN2483 TX     -> D18  (ESP32 UART2 RX)
 *   RN2483 RX     -> D19  (ESP32 UART2 TX)
 *   RN2483 RST    -> D5
 *   Output LED    -> D21
 *
 * Behaviour:
 *   PIR triggers an interrupt (RISING edge) to avoid polling and save power.
 *   On motion: LED turns on immediately and "Motion Detected" is sent over LoRa.
 *   LED turns off after MOTION_TIMEOUT_MS with no new trigger.
 */

#include <HardwareSerial.h>

// ── Pin definitions ──────────────────────────────────────────────────────────
#define PIR_PIN      4    // PIR sensor data output
#define LORA_RX_PIN  18   // ESP32 UART2 RX  ← RN2483 TX
#define LORA_TX_PIN  19   // ESP32 UART2 TX  → RN2483 RX
#define LORA_RST_PIN 5    // RN2483 hardware reset
#define LED_PIN      21   // Output LED (positive leg)

// ── Timing ───────────────────────────────────────────────────────────────────
#define MOTION_TIMEOUT_MS  (5UL * 1000UL)   // LED stays on 5 s after last trigger

// ── LoRa payload ─────────────────────────────────────────────────────────────
// "Motion Detected" encoded as ASCII hex for the RN2483 radio tx command
#define LORA_PAYLOAD "4D6F74696F6E2044657465637465640D"

// ── Globals ───────────────────────────────────────────────────────────────────
HardwareSerial loraSerial(2);   // UART2

volatile bool     motionFlag  = false;
volatile unsigned long lastTrigger = 0;

bool ledOn = false;

// ── ISR ───────────────────────────────────────────────────────────────────────
void ARDUINO_ISR_ATTR motionISR() {
  lastTrigger = millis();
  motionFlag  = true;
}

// ── Helpers ───────────────────────────────────────────────────────────────────
void loraCmd(const char* cmd) {
  loraSerial.println(cmd);
  String resp = loraSerial.readStringUntil('\n');
  Serial.print("  >> ");
  Serial.println(resp);
}

void loraCmdPrint(const char* cmd) {
  Serial.print("[CMD] ");
  Serial.println(cmd);
  loraCmd(cmd);
}

void lora_autobaud() {
  Serial.println("Auto-baud RN2483...");
  String response = "";
  while (response == "") {
    delay(1000);
    loraSerial.write((byte)0x00);
    loraSerial.write(0x55);
    loraSerial.println();
    loraSerial.println("sys get ver");
    response = loraSerial.readStringUntil('\n');
  }
  Serial.println("Auto-baud OK: " + response);
}

void lora_send(const char* hexPayload) {
  String cmd = String("radio tx ") + hexPayload;
  loraSerial.println(cmd);

  // First response: "ok" or error
  String r1 = loraSerial.readStringUntil('\n');
  Serial.println("[TX r1] " + r1);

  if (r1.indexOf("ok") == 0) {
    // Second response: "radio_tx_ok" once transmission completes
    String r2 = loraSerial.readStringUntil('\n');
    Serial.println("[TX r2] " + r2);
  }
}

// ── Setup ─────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Motion Sensor LoRa TX ===");

  // LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // PIR — interrupt on rising edge (motion start)
  pinMode(PIR_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), motionISR, RISING);

  // RN2483 hardware reset
  pinMode(LORA_RST_PIN, OUTPUT);
  digitalWrite(LORA_RST_PIN, LOW);
  delay(200);
  digitalWrite(LORA_RST_PIN, HIGH);
  delay(500);

  // UART2 for RN2483
  loraSerial.begin(57600, SERIAL_8N1, LORA_RX_PIN, LORA_TX_PIN);
  loraSerial.setTimeout(2000);

  lora_autobaud();

  // Flush any stale bytes
  while (loraSerial.available()) loraSerial.read();

  // Radio configuration (matching partner RX settings)
  loraCmdPrint("mac pause");
  loraCmdPrint("radio set mod lora");
  loraCmdPrint("radio set freq 869100000");
  loraCmdPrint("radio set pwr 14");
  loraCmdPrint("radio set sf sf7");
  loraCmdPrint("radio set afcbw 41.7");
  loraCmdPrint("radio set rxbw 125");
  loraCmdPrint("radio set prlen 8");
  loraCmdPrint("radio set crc on");
  loraCmdPrint("radio set iqi off");
  loraCmdPrint("radio set cr 4/5");
  loraCmdPrint("radio set wdt 60000");
  loraCmdPrint("radio set sync 12");
  loraCmdPrint("radio set bw 125");

  Serial.println("Setup complete. Waiting for motion...");
}

// ── Loop ──────────────────────────────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  // New motion trigger
  if (motionFlag) {
    motionFlag = false;

    if (!ledOn) {
      digitalWrite(LED_PIN, HIGH);
      ledOn = true;
      Serial.println("MOTION DETECTED — LED on, transmitting...");
      lora_send(LORA_PAYLOAD);
    } else {
      // Continuous motion: re-arm timer, no repeat TX to protect duty cycle
      Serial.println("MOTION (continuous) — timer reset");
    }
  }

  // Turn LED off after timeout with no new trigger
  if (ledOn && (now - lastTrigger > MOTION_TIMEOUT_MS)) {
    digitalWrite(LED_PIN, LOW);
    ledOn = false;
    Serial.println("Motion stopped — LED off");
  }
}
