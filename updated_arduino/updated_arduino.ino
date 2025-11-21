/*
  High-speed SD logger for Teensy 4.1
  - Samples A7, A8, A9 at 10 kHz (sampleInterval = 100 us)
  - Duration: 5 seconds (DURATION_MS)
  - CSV output: Time Elapsed (ms), Sensor 1, Sensor 2, Sensor 3
  - Buffered writes to SD (writes happen in chunks for speed)
  - Uses SdFat library for faster SD access
*/

#include <Arduino.h>
#define BUILTIN_SDCARD 254
#include <SdFat.h>

// ----------------- config -----------------
const uint32_t SAMPLE_INTERVAL_US = 100;    // 100 microseconds -> 10 kHz
const uint32_t DURATION_MS = 5000;          // 5 seconds
const uint8_t NUM_SENSORS = 3;

const uint8_t PIN_S1 = A7;   // sensor 1
const uint8_t PIN_S2 = A8;   // sensor 2
const uint8_t PIN_S3 = A9;   // sensor 3

// SD / buffer settings
SdFat sd;
SdFile dataFile;
const uint32_t BUFFER_SIZE = 16 * 1024;     // 16 KB buffer (tuneable)
static char buffer[BUFFER_SIZE];
uint32_t bufPos = 0;

// Filename buffer
char filename[32];

// ----------------- helpers -----------------
void bufferWrite(const char* s, size_t len) {
  // append to in-memory buffer; flush to SD if full
  if (len == 0) return;
  if (bufPos + len >= BUFFER_SIZE) {
    // write existing buffer to SD
    if (!dataFile.isOpen()) return;
    dataFile.write((uint8_t*)buffer, bufPos);
    dataFile.sync();
    bufPos = 0;
  }
  memcpy(buffer + bufPos, s, len);
  bufPos += len;
}

void flushBufferToSD() {
  if (bufPos == 0) return;
  if (!dataFile.isOpen()) return;
  dataFile.write((uint8_t*)buffer, bufPos);
  dataFile.sync();
  bufPos = 0;
}

void safeDelayMs(uint32_t ms) {
  // small helper to wait while allowing SD flushes; not used in loop timing
  uint32_t end = millis() + ms;
  while (millis() < end) {
    // nothing
  }
}

// ----------------- setup / main -----------------
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) { } // wait briefly for serial (optional)

  // Init SD
  if (!sd.begin(BUILTIN_SDCARD)) {
    Serial.println("SD init failed!");
    while (1) delay(1000);
  }

  // Create a timestamped filename
  uint32_t t = millis();
  // Very simple unique filename using millis. If you want date-time, use RTC or Pi naming.
  snprintf(filename, sizeof(filename), "data_%lu.csv", t);

  if (!dataFile.open(filename, O_RDWR | O_CREAT | O_TRUNC)) {
    Serial.println("Failed to open data file!");
    while (1) delay(1000);
  }

  // Write CSV header
  const char* header = "Time Elapsed, Sensor 1, Sensor 2, Sensor 3\n";
  dataFile.write((const uint8_t*)header, strlen(header));
  dataFile.sync();

  Serial.print("Logging to: ");
  Serial.println(filename);
  Serial.println("Starting in 200 ms...");
  delay(200);
}

void loop() {
  // Prepare timing
  uint32_t startMicros = micros();
  uint32_t endMicros = startMicros + (DURATION_MS * 1000UL);
  uint32_t nextSample = startMicros;

  // Sampling loop
  while ((int32_t)(micros() - endMicros) < 0) { // while micros() < endMicros, taking signed to avoid wrap issues
    uint32_t now = micros();
    if ((int32_t)(now - nextSample) >= 0) {
      // read sensors
      uint16_t s1 = analogRead(PIN_S1);
      uint16_t s2 = analogRead(PIN_S2);
      uint16_t s3 = analogRead(PIN_S3);

      // compute elapsed milliseconds (rounded)
      uint32_t elapsed_ms = (now - startMicros) / 1000UL;

      // format CSV line into a small local buffer
      // Example: "12,512,600,700\n"
      char line[64];
      int len = snprintf(line, sizeof(line), "%lu,%u,%u,%u\n",
                         (unsigned long)elapsed_ms, (unsigned int)s1, (unsigned int)s2, (unsigned int)s3);

      // append to RAM buffer and flush to SD when needed
      bufferWrite(line, (size_t)len);

      // schedule next sample
      nextSample += SAMPLE_INTERVAL_US;
      // If we're significantly behind (shouldn't normally happen), catch up.
      
    }
    // allow other background stuff if needed (keeps loop from locking)
    // but do NOT put delay() here or you'll destroy timing.
    // A tiny spin
    
  }

  // finished sampling - flush buffer to SD
  flushBufferToSD();
  dataFile.close();

  Serial.println("Recording complete.");
  Serial.print("File saved: ");
  Serial.println(filename);

  // Halt here (you can change to loop or power-off)
  while (1) {
    delay(1000);
  }
}