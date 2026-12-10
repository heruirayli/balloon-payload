// Reads everything on the SD card and sends it over Serial (USB)
// Send D to start a readout, scripts/read-sd.ps1 does this and saves it

#include <SPI.h>
#include "SD.h"



#define SPI0_MI 16
#define SPI0_MO 19
#define SPI0_SCK 18
#define SD_CS 17

#define USB_BAUD 9600
#define DELAY_HINT_MS 3000 // Time between ready messages
#define DUMP_COMMAND 'D' // Character that starts a readout
#define COPY_BUFFER_BYTES 512 // Bytes copied from a file at a time

#define READY_TEXT "# Send D to read out the SD card"
#define START_TEXT "=== SD READOUT ==="
#define END_TEXT "=== END SD READOUT ==="



unsigned long timer_hint = 0;



// Sends one file between start and end markers
void sendFile(File& entry, const String& path) {
  Serial.println("--- FILE " + path + " (" + String((unsigned long)entry.size()) + " bytes) ---");

  // Copy the file in chunks
  uint8_t buffer[COPY_BUFFER_BYTES];
  while (entry.available()) {
    int count = entry.read(buffer, sizeof(buffer));
    Serial.write(buffer, count);
  }

  Serial.println("--- END FILE " + path + " ---");
}

// Sends every file in a folder, and the folders inside it
void sendFolder(File& folder, const String& path) {
  while (true) {
    File entry = folder.openNextFile();
    if (!entry) {
      break;
    }

    // Go into folders, send files
    String entryPath = path + entry.name();
    if (entry.isDirectory()) {
      Serial.println("--- FOLDER " + entryPath + "/ ---");
      sendFolder(entry, entryPath + "/");
    } else {
      sendFile(entry, entryPath);
    }
    entry.close();
  }
}

void sendSD() {
  Serial.println(START_TEXT);

  // Mount the card fresh each time
  SD.end(false);
  if (!SD.begin(SD_CS)) {
    Serial.println("SD card not found");
    Serial.println(END_TEXT);
    return;
  }

  // Everything from the top folder down
  File root = SD.open("/");
  sendFolder(root, "/");
  root.close();

  Serial.println(END_TEXT);
}



void setup() {
  // Start Serial (USB) and SPI0
  Serial.begin(USB_BAUD);
  SPI.setSCK(SPI0_SCK);
  SPI.setMISO(SPI0_MI);
  SPI.setMOSI(SPI0_MO);
}



void loop() {
  // Start a readout when asked
  if (Serial.available()) {
    char command = Serial.read();
    if (command == DUMP_COMMAND) {
      sendSD();
    }
  }

  // Say it's ready every few seconds
  if (millis() - timer_hint >= DELAY_HINT_MS) {
    timer_hint = millis();
    Serial.println(READY_TEXT);
  }
}
