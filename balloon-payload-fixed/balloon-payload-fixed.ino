#include <SoftwareSerial.h>

#include <IridiumSBD.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BMP3XX.h>
#include <Adafruit_BNO055.h>
#include <Adafruit_GPS.h>
#include "SD.h"
#include "Wire.h"



#define DELAY_SENSORS 4 // Seconds between log rows
#define DELAY_RB_SEND 60 // Seconds between RockBLOCK frames
#define DELAY_SD_RETRY 30 // Seconds between SD card retries while it's down
#define DELAY_BNO_RETRY 60 // Seconds between BNO055 restarts while it's down
#define SERIAL_WAIT_MS 5000 // Time to open the serial monitor
#define MS_PER_S 1000

#define I2C0_SDA 4
#define I2C0_SCL 5

#define I2C1_SDA 6
#define I2C1_SCL 7

#define SPI0_MI 16
#define SPI0_MO 19
#define SPI0_SCK 18
#define SD_CS 17

// DO NOT TOUCH: This appears flipped, but is actually correct
#define UART0_TX 1
#define UART0_RX 0

#define UART1_TX 8
#define UART1_RX 9

#define USB_BAUD 9600
#define GPS_BAUD 9600
#define RB_BAUD 19200

#define LOG_FILE "flight.csv"
#define BOOT_LOG_FILE "boot.txt" // One line per power-on: which parts started
#define SD_DECIMALS 2 // Decimal places for readings on SD
#define SD_LATLON_DECIMALS 6 // Decimal places for lat / lon on SD

#define GPS_REPLY_WAIT_MS 1500 // Time to wait for the GPS to answer a command
#define GPS_BALLOON_TRIES 3 // Attempts to switch on balloon mode at start-up
#define GPS_NO_READING -1 // Logged as the altitude until the first fix
#define PMTK_BALLOON_MODE "$PMTK886,3*2B" // Keeps the GPS working up to 80 km
#define PMTK_BALLOON_MODE_ID "886"
#define PMTK_SBAS_ID "313" // Command ID of PMTK_ENABLE_SBAS
#define PMTK_WAAS_ID "301" // Command ID of PMTK_ENABLE_WAAS
#define PMTK_ACK_PREFIX "$PMTK001,"
#define PMTK_ACK_ACCEPTED '3'
#define PMTK_ACK_FAILED '2'
#define PMTK_ACK_UNSUPPORTED '1'
#define NMEA_DEG_SCALE 100 // NMEA gives lat / lon as degrees * 100 + minutes
#define MIN_PER_DEG 60.0
#define HOURS_PER_DAY 24
#define MIN_PER_HOUR 60
#define HHMM_HOUR_SCALE 100 // Hours * 100 + minutes
#define TWO_DIGITS 10 // Values below this get a leading zero
#define TIME_CORRECTION_HH -7
#define TIME_CORRECTION_MM 0

#define RB_STARTUP_TIMEOUT_S 20
#define RB_CREDIT_BYTES 50 // One RockBLOCK credit covers a message up to this long
#define RB_LATLON_DECIMALS 4 // About 11 m
#define RB_ALT_DECIMALS 0
#define RB_TEMP_DECIMALS 0
#define RB_STATUS_NONE 0 // RB_status column: no send finished since the last row
#define RB_STATUS_SENT 1 // A frame went out since the last row
#define RB_STATUS_FAILED -1 // A send failed since the last row

#define BMPI_ADDR 0x77 // Internal BMP390
#define BMPE_ADDR 0x76 // External BMP280
#define BMP_NO_READING -1 // Logged until the BMP reads
#define SEA_LEVEL_PRESSURE_PA 101325.0 // Standard atmosphere, same as the BMP280's readAltitude()
#define BARO_ALT_SCALE_M 44330.0 // Barometric altitude formula
#define BARO_ALT_EXPONENT 0.1903 // Barometric altitude formula
#define PA_PER_KPA 1000.0

#define BNO_ADDR 0x28 // BNO055 IMU
#define BNO_SENSOR_ID 55 // ID the BNO055 library tags readings with
#define BNO_DECIMALS 2 // Decimal places for BNO055 readings on SD
#define BNO_NO_READING NAN // Shown as nan until the BNO055 reads
#define BNO_CAL_FILE "bno_cal.txt" // Saved by bno-cal.ino
#define BNO_CAL_VALUES 11 // Numbers in a saved calibration





struct MessagePayload {
  int time_HHMM = 0, time_SS = 0;
  float BMPi_P_Pa = BMP_NO_READING, BMPi_T_degC = BMP_NO_READING, BMPi_h_m = BMP_NO_READING;
  float BMPe_P_Pa = BMP_NO_READING, BMPe_T_degC = BMP_NO_READING, BMPe_h_m = BMP_NO_READING;
  float GPS_lat_deg = 0, GPS_lon_deg = 0, GPS_alt_m = GPS_NO_READING;

  // BNO055 orientation, motion and magnetic field
  float BNO_heading_deg = BNO_NO_READING, BNO_roll_deg = BNO_NO_READING, BNO_pitch_deg = BNO_NO_READING;
  float BNO_ax_mps2 = BNO_NO_READING, BNO_ay_mps2 = BNO_NO_READING, BNO_az_mps2 = BNO_NO_READING; // Acceleration incl. gravity
  float BNO_gx_dps = BNO_NO_READING, BNO_gy_dps = BNO_NO_READING, BNO_gz_dps = BNO_NO_READING; // Rotation rate
  float BNO_mx_uT = BNO_NO_READING, BNO_my_uT = BNO_NO_READING, BNO_mz_uT = BNO_NO_READING; // Magnetic field
  float BNO_T_degC = BNO_NO_READING;
  uint8_t BNO_cal_sys = 0, BNO_cal_gyro = 0, BNO_cal_accel = 0, BNO_cal_mag = 0; // 0 to 3, 3 is calibrated

  int lastSigQ = 0;
  int RB_status = RB_STATUS_NONE; // Result of the last send, cleared after each log row

  // Pressure is left out: it follows from hi and he with the barometric formula,
  // and leaving it out keeps the frame within one credit
  const char* RB_format = "T,LAT,LON,h,hi,he,Ti,Te,Q";
  String constructRB() {
    return String(time_HHMM) + ","
      + String(GPS_lat_deg, RB_LATLON_DECIMALS) + ","
      + String(GPS_lon_deg, RB_LATLON_DECIMALS) + ","
      + String(GPS_alt_m, RB_ALT_DECIMALS) + ","
      + String(BMPi_h_m, RB_ALT_DECIMALS) + ","
      + String(BMPe_h_m, RB_ALT_DECIMALS) + ","
      + String(BMPi_T_degC, RB_TEMP_DECIMALS) + ","
      + String(BMPe_T_degC, RB_TEMP_DECIMALS) + ","
      + String(lastSigQ);
  }

  const char* SD_format = "T,LAT,LON,h_gps,h_bmpi,h_bmpe,T_bmpi,T_bmpe,P_bmpi,P_bmpe,RBQ,RB_status,"
                          "heading,roll,pitch,ax,ay,az,gx,gy,gz,mx,my,mz,T_bno,BNO_cal\n";
  String constructSD() {
    return String(time_HHMM) + (time_SS < TWO_DIGITS ? "0" : "") + String(time_SS) + ","
      + String(GPS_lat_deg, SD_LATLON_DECIMALS) + ","
      + String(GPS_lon_deg, SD_LATLON_DECIMALS) + ","
      + String(GPS_alt_m, SD_DECIMALS) + ","
      + String(BMPi_h_m, SD_DECIMALS) + ","
      + String(BMPe_h_m, SD_DECIMALS) + ","
      + String(BMPi_T_degC, SD_DECIMALS) + ","
      + String(BMPe_T_degC, SD_DECIMALS) + ","
      + kPa(BMPi_P_Pa) + ","
      + kPa(BMPe_P_Pa) + ","
      + String(lastSigQ) + ","
      + String(RB_status)
      // BNO055 columns
      + "," + String(BNO_heading_deg, BNO_DECIMALS)
      + "," + String(BNO_roll_deg, BNO_DECIMALS)
      + "," + String(BNO_pitch_deg, BNO_DECIMALS)
      + "," + String(BNO_ax_mps2, BNO_DECIMALS)
      + "," + String(BNO_ay_mps2, BNO_DECIMALS)
      + "," + String(BNO_az_mps2, BNO_DECIMALS)
      + "," + String(BNO_gx_dps, BNO_DECIMALS)
      + "," + String(BNO_gy_dps, BNO_DECIMALS)
      + "," + String(BNO_gz_dps, BNO_DECIMALS)
      + "," + String(BNO_mx_uT, BNO_DECIMALS)
      + "," + String(BNO_my_uT, BNO_DECIMALS)
      + "," + String(BNO_mz_uT, BNO_DECIMALS)
      + "," + String(BNO_T_degC, BNO_DECIMALS)
      + "," + String(BNO_cal_sys) + String(BNO_cal_gyro) + String(BNO_cal_accel) + String(BNO_cal_mag)
      + "\n";
  }

  // Pressure in kPa, or the no-reading value as it is (dividing it would log -0.00)
  String kPa(float pressure_Pa) {
    if (pressure_Pa == BMP_NO_READING) {
      return String(BMP_NO_READING);
    }
    return String(pressure_Pa / PA_PER_KPA, SD_DECIMALS);
  }
};



SoftwareSerial GPS_Serial(UART0_TX, UART0_RX); // GPS sends on UART0_TX, so the Pico receives there
Adafruit_GPS GPS(&GPS_Serial);

SoftwareSerial RB_Serial(UART1_RX, UART1_TX);
IridiumSBD RB(RB_Serial);

Adafruit_BMP3XX bmpi; // Internal sensor is a BMP390
Adafruit_BMP280 bmpe;
Adafruit_BNO055 bno(BNO_SENSOR_ID, BNO_ADDR, &Wire); // BNO055 IMU
File file;

bool usingGPS = false;
bool usingBMPi = false; // Internal BMP
bool usingBMPe = false; // External BMP
bool usingBNO = false; // BNO055 IMU
bool usingSD = false;
bool usingRB = false; // We should never have a case where RB is off

unsigned long timer_sensors = 0;
unsigned long timer_rb = 0;
unsigned long timer_sd = 0;
unsigned long timer_bno = 0;

MessagePayload msg;
String bootLog = ""; // What started at power-on, saved to BOOT_LOG_FILE



void readBMPi() {
  // Keep the last good values if the reading fails
  if (!bmpi.performReading()) {
    return;
  }
  msg.BMPi_P_Pa = bmpi.pressure;
  msg.BMPi_T_degC = bmpi.temperature;
  msg.BMPi_h_m = BARO_ALT_SCALE_M * (1.0 - pow(bmpi.pressure / SEA_LEVEL_PRESSURE_PA, BARO_ALT_EXPONENT));
}

void readBMPe() {
  msg.BMPe_P_Pa = bmpe.readPressure();
  msg.BMPe_T_degC = bmpe.readTemperature();
  msg.BMPe_h_m = bmpe.readAltitude();
}

void readBNO() {
  // Orientation
  imu::Vector<3> euler = bno.getVector(Adafruit_BNO055::VECTOR_EULER);
  msg.BNO_heading_deg = euler.x();
  msg.BNO_roll_deg = euler.y();
  msg.BNO_pitch_deg = euler.z();

  // Acceleration, rotation rate and magnetic field
  imu::Vector<3> accel = bno.getVector(Adafruit_BNO055::VECTOR_ACCELEROMETER);
  imu::Vector<3> gyro = bno.getVector(Adafruit_BNO055::VECTOR_GYROSCOPE);
  imu::Vector<3> mag = bno.getVector(Adafruit_BNO055::VECTOR_MAGNETOMETER);
  msg.BNO_ax_mps2 = accel.x();
  msg.BNO_ay_mps2 = accel.y();
  msg.BNO_az_mps2 = accel.z();
  msg.BNO_gx_dps = gyro.x();
  msg.BNO_gy_dps = gyro.y();
  msg.BNO_gz_dps = gyro.z();
  msg.BNO_mx_uT = mag.x();
  msg.BNO_my_uT = mag.y();
  msg.BNO_mz_uT = mag.z();

  // Temperature and calibration
  msg.BNO_T_degC = bno.getTemp();
  bno.getCalibration(&msg.BNO_cal_sys, &msg.BNO_cal_gyro, &msg.BNO_cal_accel, &msg.BNO_cal_mag);
}

// Loads the calibration saved by bno-cal.ino from the SD card
bool loadBNOCal() {
  File calFile = SD.open(BNO_CAL_FILE, FILE_READ);
  if (!calFile) {
    return false;
  }

  // Use the first line that isn't a comment
  String line = "";
  while (calFile.available() && line.length() == 0) {
    line = calFile.readStringUntil('\n');
    line.trim();
    if (line.startsWith("#")) {
      line = "";
    }
  }
  calFile.close();

  // Check it has the right count of numbers
  int fields = 1;
  for (unsigned int i = 0; i < line.length(); i++) {
    if (line[i] == ',') {
      fields++;
    }
  }
  if (line.length() == 0 || fields != BNO_CAL_VALUES) {
    return false;
  }

  // Split the line into numbers
  int16_t values[BNO_CAL_VALUES];
  int start = 0;
  for (int i = 0; i < BNO_CAL_VALUES; i++) {
    int comma = line.indexOf(',', start);
    if (comma < 0) {
      comma = line.length();
    }
    values[i] = line.substring(start, comma).toInt();
    start = comma + 1;
  }

  // Same order as bno-cal.ino saves them
  adafruit_bno055_offsets_t offsets;
  int next = 0;
  offsets.accel_offset_x = values[next++];
  offsets.accel_offset_y = values[next++];
  offsets.accel_offset_z = values[next++];
  offsets.mag_offset_x = values[next++];
  offsets.mag_offset_y = values[next++];
  offsets.mag_offset_z = values[next++];
  offsets.gyro_offset_x = values[next++];
  offsets.gyro_offset_y = values[next++];
  offsets.gyro_offset_z = values[next++];
  offsets.accel_radius = values[next++];
  offsets.mag_radius = values[next++];
  bno.setSensorOffsets(offsets);
  return true;
}

// Starts the BNO055 in full sensor fusion and loads its calibration from SD
bool startBNO() {
  if (!bno.begin(OPERATION_MODE_NDOF)) {
    return false;
  }
  if (usingSD && loadBNOCal()) {
    Serial.println("BNO calibration loaded");
  } else {
    Serial.println("No BNO calibration on SD");
  }
  return true;
}

// A BNO055 that lost power restarts in config mode and reads zeros, so restart it
void checkBNO() {
  if (bno.getMode() == OPERATION_MODE_NDOF) {
    return;
  }
  if (millis() - timer_bno < DELAY_BNO_RETRY * MS_PER_S) {
    return;
  }
  timer_bno = millis();
  Serial.println("BNO left fusion mode, restarting it");
  startBNO();
}

void readGPS() {
  if (!GPS.fix) {
    return;
  }
  // GPS.PDOP
  // GPS.HDOP
  // GPS.satellites
  msg.time_HHMM =
    ((GPS.hour + HOURS_PER_DAY + TIME_CORRECTION_HH) % HOURS_PER_DAY) * HHMM_HOUR_SCALE
    + ((GPS.minute + MIN_PER_HOUR + TIME_CORRECTION_MM) % MIN_PER_HOUR);
  msg.time_SS = GPS.seconds;
  int latdeg = GPS.latitude / NMEA_DEG_SCALE;
  int londeg = GPS.longitude / NMEA_DEG_SCALE;
  msg.GPS_lat_deg = (latdeg + (GPS.latitude - NMEA_DEG_SCALE * latdeg) / MIN_PER_DEG) * (GPS.lat == 'S' ? -1 : 1);
  msg.GPS_lon_deg = (londeg + (GPS.longitude - NMEA_DEG_SCALE * londeg) / MIN_PER_DEG) * (GPS.lon == 'W' ? -1 : 1);
  msg.GPS_alt_m = GPS.altitude;
}

// Takes every waiting GPS byte and parses each full sentence
// The serial buffer only holds about 30 ms of data, so this runs between the slower sensor reads too
void drainGPS() {
  if (!usingGPS) {
    return;
  }
  while (GPS.available()) {
    GPS.read();
    if (GPS.newNMEAreceived()) {
      GPS.parse(GPS.lastNMEA());
    }
  }
}

// Sends a command to the GPS and returns the reply line that starts with replyPrefix
String commandGPS(const char* command, const String& replyPrefix) {
  GPS.sendCommand(command);

  // Read GPS lines until the reply arrives or time runs out
  unsigned long start = millis();
  while (millis() - start < GPS_REPLY_WAIT_MS) {
    while (GPS.available()) {
      GPS.read();
    }
    if (!GPS.newNMEAreceived()) {
      continue;
    }

    String line = GPS.lastNMEA();
    line.trim();
    if (line.startsWith(replyPrefix)) {
      return line;
    }
  }
  return "";
}

// Sends a setting to the GPS and says whether it was accepted
String setGPS(const char* command, const char* commandId) {
  String reply = commandGPS(command, String(PMTK_ACK_PREFIX) + commandId + ",");
  if (reply.length() == 0) {
    return "no reply";
  }

  // The result flag follows the command ID
  int flagAt = reply.indexOf(',', String(PMTK_ACK_PREFIX).length()) + 1;
  char flag = reply[flagAt];
  if (flag == PMTK_ACK_ACCEPTED) {
    return "accepted";
  } else if (flag == PMTK_ACK_FAILED) {
    return "failed";
  } else if (flag == PMTK_ACK_UNSUPPORTED) {
    return "not supported";
  }
  return "invalid command";
}

// Prints a start-up result and keeps it for BOOT_LOG_FILE
void noteBoot(const String& line) {
  Serial.println(line);
  bootLog += line + "; ";
}

// Mounts the SD card and opens the log. Also used to bring the card back after a failure
bool startSD() {
  // Close anything left from a failed start
  if (file) {
    file.close();
  }
  SD.end(false);

  // Mount the card and open the log
  if (!SD.begin(SD_CS)) {
    return false;
  }
  file = SD.open(LOG_FILE, FILE_WRITE);
  if (!file) {
    return false;
  }

  // New line first, in case power was cut part-way through the last row
  if (file.size() > 0) {
    file.print("\n");
  }

  // Header row for this session
  file.write(msg.SD_format);
  file.flush();
  return true;
}

void writeSD(const String& row) {
  size_t written = file.print(row);
  file.flush();

  // A short write means the card is gone, sensorLoop() retries it
  if (written < row.length()) {
    usingSD = false;
    file.close();
    timer_sd = millis();
    Serial.println("SD write failed, will retry");
  }
}

// Sends text over the RockBLOCK and keeps the result for the next log row
void sendRB(const char* text) {
  // Keep the signal quality, 0 if the check failed
  int sigQ;
  int err = RB.getSignalQuality(sigQ);
  if (err != ISBD_SUCCESS) {
    msg.lastSigQ = 0;
  } else {
    msg.lastSigQ = sigQ;
  }

  // Longer messages cost an extra credit
  if (strlen(text) > RB_CREDIT_BYTES) {
    Serial.println("Frame is " + String(strlen(text)) + " bytes, over one credit");
  }

  err = RB.sendSBDText(text);
  if (err == ISBD_SUCCESS) {
    Serial.println("Sent successfully");
    msg.RB_status = RB_STATUS_SENT;
  } else {
    Serial.println("Failed to send msg");
    msg.RB_status = RB_STATUS_FAILED;
  }
}



void setup() {
  // Start comms on I2C0, SPI0, Serial (USB)
  Wire.setSDA(I2C0_SDA);
  Wire.setSCL(I2C0_SCL);
  Wire.begin();

  Serial.begin(USB_BAUD);
  delay(SERIAL_WAIT_MS);

  SPI.setSCK(SPI0_SCK);
  SPI.setMISO(SPI0_MI);
  SPI.setMOSI(SPI0_MO);

  // Starting SD Card
  usingSD = startSD();
  if (usingSD) {
    noteBoot("SD ok");
  } else {
    noteBoot("SD failed, will retry");
  }

  // Starting GPS
  usingGPS = GPS.begin(GPS_BAUD);
  if (usingGPS) {
    GPS.sendCommand(PMTK_SET_NMEA_OUTPUT_RMCGGA);
    GPS.sendCommand(PMTK_SET_NMEA_UPDATE_1HZ); // 1 Hz update rate
    GPS.sendCommand(PGCMD_ANTENNA);

    // Balloon mode for altitudes above 18 km, tried again if the GPS doesn't confirm it
    String balloon = "";
    for (int i = 0; i < GPS_BALLOON_TRIES && balloon != "accepted"; i++) {
      balloon = setGPS(PMTK_BALLOON_MODE, PMTK_BALLOON_MODE_ID);
    }
    noteBoot("GPS balloon mode " + balloon);

    // SBAS / WAAS corrections
    noteBoot("GPS SBAS " + setGPS(PMTK_ENABLE_SBAS, PMTK_SBAS_ID));
    noteBoot("GPS WAAS " + setGPS(PMTK_ENABLE_WAAS, PMTK_WAAS_ID));
  } else {
    noteBoot("GPS failed");
  }

  // Starting Internal & External BMP sensors
  usingBMPi = bmpi.begin_I2C(BMPI_ADDR, &Wire);
  if (usingBMPi) {
    // Same settings as the external BMP280 below
    bmpi.setTemperatureOversampling(BMP3_OVERSAMPLING_2X);
    bmpi.setPressureOversampling(BMP3_OVERSAMPLING_16X);
    bmpi.setIIRFilterCoeff(BMP3_IIR_FILTER_COEFF_15);
    bmpi.setOutputDataRate(BMP3_ODR_50_HZ);
  } else {
    noteBoot("Internal BMP failed");
  }

  // v v v v v v v v
  // COMMENT TO IGNORE EXTERNAL BMP
  usingBMPe = bmpe.begin(BMPE_ADDR);
  if (usingBMPe) {
    bmpe.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                     Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                     Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                     Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                     Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */
  } else {
    noteBoot("External BMP failed");
  }
  // ^ ^ ^ ^ ^ ^ ^ ^

  // Starting BNO055 IMU, with the calibration saved by bno-cal.ino
  usingBNO = startBNO();
  if (!usingBNO) {
    noteBoot("BNO failed");
  }

  // Starting RockBlock (after all sensors)
  pinMode(LED_BUILTIN, OUTPUT);
  RB_Serial.begin(RB_BAUD);
  RB.adjustStartupTimeout(RB_STARTUP_TIMEOUT_S);
  RB.adjustSendReceiveTimeout(2 * DELAY_RB_SEND);
  if (startRB()) {
    noteBoot("RB ok");
  } else {
    noteBoot("RB failed, will retry");
  }

  // Save what started, so a bad start shows on the card too
  if (usingSD) {
    File bootFile = SD.open(BOOT_LOG_FILE, FILE_WRITE);
    if (bootFile) {
      bootFile.println(bootLog);
      bootFile.close();
    }
  }

  // The first frame waits a full DELAY_RB_SEND, startRB() has just sent the column list
  timer_rb = millis();
}

// Tries to start the RockBlock. On failure, logging carries on and loop()
// retries every DELAY_RB_SEND seconds. The LED stays on while RB is down.
// Sensors keep logging during the attempt through ISBDCallback().
bool startRB() {
  int err = RB.begin();
  if (err != ISBD_SUCCESS) {
    Serial.println("RB failed; continuing without it, will retry");
    digitalWrite(LED_BUILTIN, HIGH);
    return false;
  }
  digitalWrite(LED_BUILTIN, LOW);
  usingRB = true;
  sendRB(msg.RB_format);
  return true;
}

void sensorLoop() {
  drainGPS();

  if (millis() - timer_sensors < DELAY_SENSORS * MS_PER_S) {
    return;
  }
  timer_sensors = millis();

  // Read the sensors, emptying the GPS buffer between the slow ones
  if (usingBMPi) {
    readBMPi();
  }
  drainGPS();
  if (usingBMPe) {
    readBMPe();
  }
  if (usingBNO) {
    checkBNO();
    readBNO();
  }
  drainGPS();
  if (usingGPS) {
    readGPS();
  }

  // Bring the SD card back if it dropped out
  if (!usingSD && millis() - timer_sd >= DELAY_SD_RETRY * MS_PER_S) {
    timer_sd = millis();
    usingSD = startSD();
    if (usingSD) {
      Serial.println("SD back");
    }
  }

  // Log the row, then clear the send result so each send shows once
  String row = msg.constructSD();
  if (usingSD) {
    writeSD(row);
  }
  Serial.print(row);
  msg.RB_status = RB_STATUS_NONE;
  drainGPS();
}





void loop() {
  // Must run every time
  sensorLoop();

  if (millis() - timer_rb > DELAY_RB_SEND * MS_PER_S) {
    timer_rb = millis();
    if (usingRB) {
      sendRB(msg.constructRB().c_str());
    } else {
      startRB();
    }
  }
}

bool ISBDCallback() {
  sensorLoop();
  return true;
}
