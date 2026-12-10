// BNO055 calibration, same wiring as balloon-payload.ino
// Shows calibration live and saves it to the SD card once it reaches 3333
// balloon-payload.ino and tools/bench-test/bench-test.ino load the saved file at start-up

#include <Adafruit_BNO055.h>
#include <SPI.h>
#include "SD.h"
#include "Wire.h"



#define I2C0_SDA 4
#define I2C0_SCL 5

#define SPI0_MI 16
#define SPI0_MO 19
#define SPI0_SCK 18
#define SD_CS 17

#define USB_BAUD 9600
#define DELAY_STATUS_MS 1000 // Time between status lines
#define DELAY_RETRY_MS 5000 // Time between start retries
#define SAVE_COMMAND 'S' // Character that saves the calibration again

#define BNO_ADDR 0x28 // BNO055 IMU
#define BNO_SENSOR_ID 55 // ID the BNO055 library tags readings with
#define BNO_CAL_FILE "bno_cal.txt"
#define BNO_CAL_DONE 3 // Highest calibration level



Adafruit_BNO055 bno(BNO_SENSOR_ID, BNO_ADDR, &Wire); // BNO055 IMU

bool usingSD = false;
bool usingBNO = false; // BNO055 IMU
bool savedCal = false; // True once this calibration is on the SD card

uint8_t BNO_cal_sys = 0, BNO_cal_gyro = 0, BNO_cal_accel = 0, BNO_cal_mag = 0; // 0 to 3, 3 is calibrated

unsigned long timer_status = 0;
unsigned long timer_retry = 0;



// Calibration as four digits: system, gyro, accel, mag
String calText() {
  return String(BNO_cal_sys) + String(BNO_cal_gyro) + String(BNO_cal_accel) + String(BNO_cal_mag);
}

// What to do next to raise the lowest calibration
String nextStep() {
  if (BNO_cal_gyro < BNO_CAL_DONE) {
    return "keep the board still";
  }
  if (BNO_cal_accel < BNO_CAL_DONE) {
    return "hold still for 3-5 s in each of 6 positions (flat, upside down, each edge)";
  }
  if (BNO_cal_mag < BNO_CAL_DONE) {
    return "move slowly in a figure-8, away from metal and the laptop";
  }
  if (BNO_cal_sys < BNO_CAL_DONE) {
    return "keep moving gently, system catches up last";
  }
  return "done";
}

// Saves the calibration offsets to the SD card
bool saveBNOCal() {
  adafruit_bno055_offsets_t offsets;

  // Offsets are only given out once fully calibrated
  if (!bno.getSensorOffsets(offsets)) {
    return false;
  }

  // Replace any older calibration
  SD.remove(BNO_CAL_FILE);
  File calFile = SD.open(BNO_CAL_FILE, FILE_WRITE);
  if (!calFile) {
    return false;
  }

  // One line, same order as adafruit_bno055_offsets_t
  String line = String(offsets.accel_offset_x)
    + "," + String(offsets.accel_offset_y)
    + "," + String(offsets.accel_offset_z)
    + "," + String(offsets.mag_offset_x)
    + "," + String(offsets.mag_offset_y)
    + "," + String(offsets.mag_offset_z)
    + "," + String(offsets.gyro_offset_x)
    + "," + String(offsets.gyro_offset_y)
    + "," + String(offsets.gyro_offset_z)
    + "," + String(offsets.accel_radius)
    + "," + String(offsets.mag_radius);
  calFile.println("# accel x,y,z, mag x,y,z, gyro x,y,z, accel radius, mag radius");
  calFile.println(line);
  calFile.close();

  Serial.println("# Saved to " BNO_CAL_FILE ": " + line);
  return true;
}

void startParts() {
  // Starting SD Card
  if (!usingSD) {
    usingSD = SD.begin(SD_CS);
    if (!usingSD) {
      Serial.println("# SD card not found, will retry");
    }
  }

  // Starting BNO055 with full sensor fusion
  if (!usingBNO) {
    usingBNO = bno.begin(OPERATION_MODE_NDOF);
    if (!usingBNO) {
      Serial.println("# BNO055 not found, will retry");
    }
  }
}



void setup() {
  // Start Serial (USB), I2C0 and SPI0
  Serial.begin(USB_BAUD);
  Wire.setSDA(I2C0_SDA);
  Wire.setSCL(I2C0_SCL);
  Wire.begin();
  SPI.setSCK(SPI0_SCK);
  SPI.setMISO(SPI0_MI);
  SPI.setMOSI(SPI0_MO);

  startParts();
  timer_retry = millis();
}



void loop() {
  // Retry parts that are down
  if ((!usingSD || !usingBNO) && millis() - timer_retry >= DELAY_RETRY_MS) {
    timer_retry = millis();
    startParts();
  }

  // Save again when asked
  if (Serial.available()) {
    char command = Serial.read();
    if (command == SAVE_COMMAND) {
      savedCal = false;
    }
  }

  if (millis() - timer_status < DELAY_STATUS_MS || !usingBNO) {
    return;
  }
  timer_status = millis();

  // Status line
  bno.getCalibration(&BNO_cal_sys, &BNO_cal_gyro, &BNO_cal_accel, &BNO_cal_mag);
  Serial.println("# cal " + calText() + " (system, gyro, accel, mag, 3333 is done) -> " + nextStep());

  // Save once when fully calibrated
  if (!savedCal && bno.isFullyCalibrated()) {
    if (!usingSD) {
      Serial.println("# Fully calibrated, but there's no SD card to save to");
    } else if (saveBNOCal()) {
      savedCal = true;
      Serial.println("# Calibration saved. Send S to save again");
    } else {
      Serial.println("# Saving failed, will try again");
    }
  }
}
