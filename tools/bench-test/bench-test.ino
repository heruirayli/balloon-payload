// Bench test for the balloon payload, same wiring as balloon-payload.ino
// Logs to SD and Serial (USB) even when parts fail, and retries the ones that do

#include <SoftwareSerial.h>

#include <IridiumSBD.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BMP3XX.h>
#include <Adafruit_BNO055.h>
#include <Adafruit_GPS.h>
#include "SD.h"
#include "Wire.h"



#define DELAY_LOG_MS 2000 // Time between log rows
#define DELAY_RETRY_MS 10000 // Time between SD and BMP retries
#define DELAY_RB_MS 60000 // Time between RockBLOCK checks
#define SERIAL_WAIT_MS 3000 // Time to open the serial monitor
#define LOG_FILE "bench.csv"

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
#define GPS_REPLY_WAIT_MS 1500 // Time to wait for the GPS to answer a command
#define PMTK_BALLOON_MODE "$PMTK886,3*2B" // Keeps the GPS working up to 80 km
#define PMTK_BALLOON_MODE_ID "886"
#define PMTK_SBAS_ID "313" // Command ID of PMTK_ENABLE_SBAS
#define PMTK_WAAS_ID "301" // Command ID of PMTK_ENABLE_WAAS
#define PMTK_ACK_PREFIX "$PMTK001,"
#define PMTK_RELEASE_PREFIX "$PMTK705," // Reply to PMTK_Q_RELEASE
#define PMTK_ACK_ACCEPTED '3'
#define PMTK_ACK_FAILED '2'
#define PMTK_ACK_UNSUPPORTED '1'
#define RB_BAUD 19200
#define RB_STARTUP_TIMEOUT_S 20
#define RB_SIGQ_MAX 5 // Signal quality runs 0 to 5
#define RB_SIGQ_NONE -1 // No signal reading

#define BMPI_ADDR 0x77 // Internal BMP390
#define BMPE_ADDR 0x76 // External BMP280
#define BNO_ADDR 0x28 // BNO055 IMU
#define BNO_SENSOR_ID 55 // ID the BNO055 library tags readings with
#define BNO_CHIP_ID_REG 0x00
#define BNO_CHIP_ID 0xA0
#define BNO_CAL_FILE "bno_cal.txt" // Saved by bno-cal.ino
#define BNO_CAL_VALUES 11 // Numbers in a saved calibration
#define I2C_ADDR_FIRST 1 // First address to scan
#define I2C_ADDR_LAST 126 // Last address to scan

#define BMP280_ID_REG 0xD0 // Chip ID register on BMP280, BME280, BMP180
#define BMP3_ID_REG 0x00 // Chip ID register on BMP388, BMP390
#define ID_BMP280 0x58
#define ID_BMP280_SAMPLE_A 0x56 // BMP280 engineering sample
#define ID_BMP280_SAMPLE_B 0x57 // BMP280 engineering sample
#define ID_BME280 0x60
#define ID_BMP180 0x55
#define ID_BMP388 0x50
#define ID_BMP390 0x60
#define REG_READ_FAILED -1
#define HEX_PAD_BELOW 0x10 // Values below this get a leading 0

#define SEA_LEVEL_PRESSURE_PA 101325.0 // Standard atmosphere
#define BARO_ALT_SCALE_M 44330.0 // Barometric altitude formula
#define BARO_ALT_EXPONENT 0.1903 // Barometric altitude formula
#define PA_PER_KPA 1000.0
#define NMEA_DEG_SCALE 100 // NMEA gives position as ddmm.mmmm
#define MIN_PER_DEG 60.0

#define TIME_TEXT_LEN 12 // Room for hh:mm:ss
#define LATLON_DECIMALS 6
#define ALT_GPS_DECIMALS 1
#define BMP_DECIMALS 2
#define KPA_DECIMALS 3
#define BNO_DECIMALS 2



SoftwareSerial GPS_Serial(UART0_TX, UART0_RX); // GPS sends on UART0_TX, so the Pico receives there
Adafruit_GPS GPS(&GPS_Serial);

SoftwareSerial RB_Serial(UART1_RX, UART1_TX);
IridiumSBD RB(RB_Serial);

Adafruit_BMP3XX bmpi; // Internal BMP390
Adafruit_BMP280 bmpe; // External BMP280
Adafruit_BNO055 bno(BNO_SENSOR_ID, BNO_ADDR, &Wire); // BNO055 IMU
File file;

bool usingSD = false;
bool usingBMPi = false; // Internal BMP
bool usingBMPe = false; // External BMP
bool usingBNO = false; // BNO055 IMU
bool usingRB = false;
bool checkingRB = false; // True while a RockBLOCK call is running

int RB_sigQ = RB_SIGQ_NONE;
int RB_lastErr = ISBD_SUCCESS;
unsigned long GPS_bytes = 0; // Bytes received from the GPS
unsigned long GPS_sentences = 0; // Full sentences parsed
unsigned long SD_rows = 0; // Rows written since boot
String GPS_setupText = ""; // How the GPS answered the setup commands

float BMPi_P_Pa = NAN, BMPi_T_degC = NAN, BMPi_h_m = NAN;
float BMPe_P_Pa = NAN, BMPe_T_degC = NAN, BMPe_h_m = NAN;

float BNO_heading_deg = NAN, BNO_roll_deg = NAN, BNO_pitch_deg = NAN;
float BNO_ax_mps2 = NAN, BNO_ay_mps2 = NAN, BNO_az_mps2 = NAN; // Acceleration incl. gravity
float BNO_gx_dps = NAN, BNO_gy_dps = NAN, BNO_gz_dps = NAN; // Rotation rate
float BNO_mx_uT = NAN, BNO_my_uT = NAN, BNO_mz_uT = NAN; // Magnetic field
float BNO_T_degC = NAN;
uint8_t BNO_cal_sys = 0, BNO_cal_gyro = 0, BNO_cal_accel = 0, BNO_cal_mag = 0; // 0 to 3, 3 is calibrated

unsigned long timer_log = 0;
unsigned long timer_retry = 0;
unsigned long timer_rb = 0;
bool ledOn = false; // Heartbeat LED state

const char* SD_format = "ms,sd,bmpi,bmpe,bno,gps_bytes,gps_fix,gps_sats,rb,rb_sigq,"
                        "utc,lat,lon,h_gps,h_bmpi,h_bmpe,T_bmpi,T_bmpe,P_bmpi_kPa,P_bmpe_kPa,"
                        "heading,roll,pitch,ax,ay,az,gx,gy,gz,mx,my,mz,T_bno,bno_cal";



// Status text for a part
String okText(bool working) {
  return working ? "OK" : "--";
}

// Formats a byte as 0x.., or -- if the read failed
String hexText(int value) {
  if (value == REG_READ_FAILED) {
    return "--";
  }

  String prefix = (value < HEX_PAD_BELOW) ? "0x0" : "0x";
  return prefix + String(value, HEX);
}

// True if something answers at this address
// Uses a one-byte read, empty writes upset the BNO055
bool isPresentI2C(TwoWire& bus, uint8_t addr) {
  if (bus.requestFrom(addr, (size_t)1) != 1) {
    return false;
  }

  // Throw away the byte that was read
  bus.read();
  return true;
}

// Lists every address that answers on an I2C bus
String scanI2C(TwoWire& bus) {
  String found = "";

  // Try each address in turn
  for (uint8_t addr = I2C_ADDR_FIRST; addr <= I2C_ADDR_LAST; addr++) {
    if (isPresentI2C(bus, addr)) {
      found += " " + hexText(addr);
    }
  }

  if (found.length() == 0) {
    return " none";
  }
  return found;
}

// Reads one register on I2C0
int readRegI2C(uint8_t addr, uint8_t reg) {
  // Point at the register
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    return REG_READ_FAILED;
  }

  // Read one byte back
  if (Wire.requestFrom(addr, (size_t)1) != 1) {
    return REG_READ_FAILED;
  }
  return Wire.read();
}

// Says which chip answers at a BMP address
String identifyBMP(uint8_t addr) {
  int oldId = readRegI2C(addr, BMP280_ID_REG);
  int newId = readRegI2C(addr, BMP3_ID_REG);
  String name = "unknown";

  // Match the chip ID to a sensor
  if (oldId == ID_BMP280 || oldId == ID_BMP280_SAMPLE_A || oldId == ID_BMP280_SAMPLE_B) {
    name = "BMP280";
  } else if (oldId == ID_BME280) {
    name = "BME280 (needs the BME280 library)";
  } else if (oldId == ID_BMP180) {
    name = "BMP180/BMP085";
  } else if (newId == ID_BMP388) {
    name = "BMP388 (needs the BMP3XX library)";
  } else if (newId == ID_BMP390) {
    name = "BMP390 (needs the BMP3XX library)";
  }

  return hexText(addr)
    + " id: reg " + hexText(BMP280_ID_REG) + "=" + hexText(oldId)
    + " reg " + hexText(BMP3_ID_REG) + "=" + hexText(newId)
    + " -> " + name;
}

// Prints both I2C buses, and what sits at a BMP address that didn't start
void printScanI2C() {
  Serial.println(String("# I2C0:") + scanI2C(Wire)
    + " | I2C1:" + scanI2C(Wire1)
    + " | expected on I2C0: BMP390 (int) at " + hexText(BMPI_ADDR)
    + ", BMP280 (ext) at " + hexText(BMPE_ADDR)
    + ", BNO055 at " + hexText(BNO_ADDR));

  // Name the chips that didn't start
  if (!usingBMPi && isPresentI2C(Wire, BMPI_ADDR)) {
    Serial.println("# BMPi " + identifyBMP(BMPI_ADDR));
  }
  if (!usingBMPe && isPresentI2C(Wire, BMPE_ADDR)) {
    Serial.println("# BMPe " + identifyBMP(BMPE_ADDR));
  }
}

// Altitude from pressure, same formula as the BMP280 library
float baroAltitude(float pressure_Pa) {
  return BARO_ALT_SCALE_M * (1.0 - pow(pressure_Pa / SEA_LEVEL_PRESSURE_PA, BARO_ALT_EXPONENT));
}

bool startBMPi() {
  if (!bmpi.begin_I2C(BMPI_ADDR, &Wire)) {
    return false;
  }

  // Same settings as balloon-payload.ino
  bmpi.setTemperatureOversampling(BMP3_OVERSAMPLING_2X);
  bmpi.setPressureOversampling(BMP3_OVERSAMPLING_16X);
  bmpi.setIIRFilterCoeff(BMP3_IIR_FILTER_COEFF_15);
  bmpi.setOutputDataRate(BMP3_ODR_50_HZ);
  return true;
}

bool startBMPe() {
  if (!bmpe.begin(BMPE_ADDR)) {
    return false;
  }

  // Same settings as balloon-payload.ino
  bmpe.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                   Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                   Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                   Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                   Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */
  return true;
}

void readBMPi() {
  // A failed reading marks the sensor down so it gets retried
  if (usingBMPi && bmpi.performReading()) {
    BMPi_P_Pa = bmpi.pressure;
    BMPi_T_degC = bmpi.temperature;
    BMPi_h_m = baroAltitude(BMPi_P_Pa);
  } else {
    usingBMPi = false;
    BMPi_P_Pa = NAN;
    BMPi_T_degC = NAN;
    BMPi_h_m = NAN;
  }
}

void readBMPe() {
  // Read only while the sensor is working
  if (usingBMPe) {
    BMPe_P_Pa = bmpe.readPressure();
    BMPe_T_degC = bmpe.readTemperature();
    BMPe_h_m = baroAltitude(BMPe_P_Pa);

    // A missing sensor reads as NaN or 0 Pa
    if (isnan(BMPe_P_Pa) || BMPe_P_Pa <= 0) {
      usingBMPe = false;
    }
  }

  // Blank the readings while it's down
  if (!usingBMPe) {
    BMPe_P_Pa = NAN;
    BMPe_T_degC = NAN;
    BMPe_h_m = NAN;
  }
}

// True if a BNO055 answers with its chip ID
bool isBNO() {
  return readRegI2C(BNO_ADDR, BNO_CHIP_ID_REG) == BNO_CHIP_ID;
}

bool startBNO() {
  // Skip the library's 1 s boot wait when nothing is there
  if (!isBNO()) {
    return false;
  }

  // Full sensor fusion: orientation from accel, gyro and mag
  return bno.begin(OPERATION_MODE_NDOF);
}

void readBNO() {
  // A sensor that stops answering is marked down so it gets retried
  if (usingBNO && !isBNO()) {
    usingBNO = false;
  }

  // Blank the readings while it's down
  if (!usingBNO) {
    BNO_heading_deg = NAN;
    BNO_roll_deg = NAN;
    BNO_pitch_deg = NAN;
    BNO_ax_mps2 = NAN;
    BNO_ay_mps2 = NAN;
    BNO_az_mps2 = NAN;
    BNO_gx_dps = NAN;
    BNO_gy_dps = NAN;
    BNO_gz_dps = NAN;
    BNO_mx_uT = NAN;
    BNO_my_uT = NAN;
    BNO_mz_uT = NAN;
    BNO_T_degC = NAN;
    return;
  }

  // Orientation
  imu::Vector<3> euler = bno.getVector(Adafruit_BNO055::VECTOR_EULER);
  BNO_heading_deg = euler.x();
  BNO_roll_deg = euler.y();
  BNO_pitch_deg = euler.z();

  // Acceleration, rotation rate and magnetic field
  imu::Vector<3> accel = bno.getVector(Adafruit_BNO055::VECTOR_ACCELEROMETER);
  imu::Vector<3> gyro = bno.getVector(Adafruit_BNO055::VECTOR_GYROSCOPE);
  imu::Vector<3> mag = bno.getVector(Adafruit_BNO055::VECTOR_MAGNETOMETER);
  BNO_ax_mps2 = accel.x();
  BNO_ay_mps2 = accel.y();
  BNO_az_mps2 = accel.z();
  BNO_gx_dps = gyro.x();
  BNO_gy_dps = gyro.y();
  BNO_gz_dps = gyro.z();
  BNO_mx_uT = mag.x();
  BNO_my_uT = mag.y();
  BNO_mz_uT = mag.z();

  // Temperature and calibration
  BNO_T_degC = bno.getTemp();
  bno.getCalibration(&BNO_cal_sys, &BNO_cal_gyro, &BNO_cal_accel, &BNO_cal_mag);
}

// Calibration as four digits: system, gyro, accel, mag
String calText() {
  return String(BNO_cal_sys) + String(BNO_cal_gyro) + String(BNO_cal_accel) + String(BNO_cal_mag);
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

  // Header row for this session
  file.println(SD_format);
  file.flush();
  return true;
}

void writeSD(const String& row) {
  if (!usingSD) {
    return;
  }

  // Write and save the row
  size_t written = file.println(row);
  file.flush();

  // A short write means the card is gone
  if (written < row.length()) {
    usingSD = false;
    file.close();
    Serial.println("# SD: write failed, will retry");
    return;
  }
  SD_rows++;
}

void readGPS() {
  // Take every waiting byte and parse full sentences
  while (GPS.available()) {
    GPS.read();
    GPS_bytes++;
    if (GPS.newNMEAreceived() && GPS.parse(GPS.lastNMEA())) {
      GPS_sentences++;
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

// GPS time as hh:mm:ss UTC, blank until a sentence arrives
String timeGPS() {
  if (GPS_sentences == 0) {
    return "";
  }

  char text[TIME_TEXT_LEN];
  snprintf(text, sizeof(text), "%02d:%02d:%02d", GPS.hour, GPS.minute, GPS.seconds);
  return String(text);
}

// Converts NMEA ddmm.mmmm to decimal degrees
float degreesNMEA(float ddmm) {
  int deg = ddmm / NMEA_DEG_SCALE;
  return deg + (ddmm - NMEA_DEG_SCALE * deg) / MIN_PER_DEG;
}

// Starts the modem if needed, then reads signal quality
// Never sends a message, so it uses no credits
void checkRB() {
  checkingRB = true;

  // Start the modem, logging continues meanwhile
  if (!usingRB) {
    Serial.println("# RB: starting, logging continues");
    RB_lastErr = RB.begin();
    usingRB = (RB_lastErr == ISBD_SUCCESS);
  }

  // Read signal quality
  RB_sigQ = RB_SIGQ_NONE;
  if (usingRB) {
    int sigQ;
    RB_lastErr = RB.getSignalQuality(sigQ);
    if (RB_lastErr == ISBD_SUCCESS) {
      RB_sigQ = sigQ;
    } else {
      usingRB = false;
    }
  }

  // Report the result
  if (usingRB) {
    Serial.println("# RB: OK, signal " + String(RB_sigQ) + "/" + String(RB_SIGQ_MAX));
  } else {
    Serial.println("# RB: not responding (error " + String(RB_lastErr) + "), will retry");
  }

  checkingRB = false;
}

void retryParts() {
  // Repeat the GPS setup result so it can be seen any time
  Serial.println("# GPS setup: " + GPS_setupText);

  // Retry the SD card
  if (!usingSD) {
    usingSD = startSD();
    if (usingSD) {
      Serial.println("# SD: started, logging to " LOG_FILE);
    } else {
      Serial.println("# SD: not found, will retry");
    }
  }

  // Retry the BMPs
  if (!usingBMPi) {
    usingBMPi = startBMPi();
  }
  if (!usingBMPe) {
    usingBMPe = startBMPe();
  }

  // Retry the BNO055, and load its saved calibration once it starts
  if (!usingBNO) {
    usingBNO = startBNO();
    if (usingBNO && usingSD && loadBNOCal()) {
      Serial.println("# BNO: calibration loaded from " BNO_CAL_FILE);
    } else if (usingBNO) {
      Serial.println("# BNO: no saved calibration, starting uncalibrated");
    }
  }

  // Show the I2C buses while a BMP is down
  if (!usingBMPi || !usingBMPe) {
    printScanI2C();
  }
}

void logRow() {
  // Fresh readings
  readBMPi();
  readBMPe();
  readBNO();
  bool fix = GPS.fix;

  // GPS position, blank without a fix
  String latText = "";
  String lonText = "";
  String altText = "";
  if (fix) {
    float latDeg = degreesNMEA(GPS.latitude);
    float lonDeg = degreesNMEA(GPS.longitude);
    if (GPS.lat == 'S') {
      latDeg = -latDeg;
    }
    if (GPS.lon == 'W') {
      lonDeg = -lonDeg;
    }
    latText = String(latDeg, LATLON_DECIMALS);
    lonText = String(lonDeg, LATLON_DECIMALS);
    altText = String(GPS.altitude, ALT_GPS_DECIMALS);
  }

  // CSV row, same columns as SD_format
  String row = String(millis())
    + "," + String(int(usingSD))
    + "," + String(int(usingBMPi))
    + "," + String(int(usingBMPe))
    + "," + String(int(usingBNO))
    + "," + String(GPS_bytes)
    + "," + String(int(fix))
    + "," + String(int(GPS.satellites))
    + "," + String(int(usingRB))
    + "," + String(RB_sigQ)
    + "," + timeGPS()
    + "," + latText
    + "," + lonText
    + "," + altText
    + "," + String(BMPi_h_m, BMP_DECIMALS)
    + "," + String(BMPe_h_m, BMP_DECIMALS)
    + "," + String(BMPi_T_degC, BMP_DECIMALS)
    + "," + String(BMPe_T_degC, BMP_DECIMALS)
    + "," + String(BMPi_P_Pa / PA_PER_KPA, KPA_DECIMALS)
    + "," + String(BMPe_P_Pa / PA_PER_KPA, KPA_DECIMALS)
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
    + "," + calText();

  writeSD(row);
  Serial.println(row);

  // GPS state for the status line
  String gpsText = "no data";
  if (GPS_bytes > 0 && fix) {
    gpsText = "fix, " + String(int(GPS.satellites)) + " sats";
  } else if (GPS_bytes > 0) {
    gpsText = "no fix";
  }
  String rbText = checkingRB ? "checking" : okText(usingRB);

  // Status line, starts with # so it's easy to tell from CSV rows
  Serial.println("# SD:" + okText(usingSD) + " (" + String(SD_rows) + " rows)"
    + "  BMPi:" + okText(usingBMPi)
    + "  BMPe:" + okText(usingBMPe)
    + "  BNO:" + okText(usingBNO) + " (cal " + calText() + ")"
    + "  GPS: " + String(GPS_bytes) + " bytes, " + gpsText
    + "  RB:" + rbText);

  // Heartbeat, the LED toggles every row
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn);
}

// Everything except the RockBLOCK, also runs during RockBLOCK calls
void benchLoop() {
  readGPS();

  // Retry parts that are down
  if (millis() - timer_retry >= DELAY_RETRY_MS) {
    timer_retry = millis();
    retryParts();
  }

  // Log a row
  if (millis() - timer_log >= DELAY_LOG_MS) {
    timer_log = millis();
    logRow();
  }
}



void setup() {
  // Start Serial (USB), nothing waits on it
  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(USB_BAUD);
  delay(SERIAL_WAIT_MS);
  Serial.println("# balloon-payload bench test");
  Serial.println(String("# CSV: ") + SD_format);
  Serial.println("# Lines starting with # are status, the rest are CSV rows");

  // Start comms on I2C0, I2C1, SPI0
  Wire.setSDA(I2C0_SDA);
  Wire.setSCL(I2C0_SCL);
  Wire.begin();
  Wire1.setSDA(I2C1_SDA);
  Wire1.setSCL(I2C1_SCL);
  Wire1.begin();
  SPI.setSCK(SPI0_SCK);
  SPI.setMISO(SPI0_MI);
  SPI.setMOSI(SPI0_MO);

  // Starting GPS
  GPS.begin(GPS_BAUD);
  GPS.sendCommand(PMTK_SET_NMEA_OUTPUT_RMCGGA);
  GPS.sendCommand(PMTK_SET_NMEA_UPDATE_1HZ); // 1 Hz update rate

  // GPS balloon mode and SBAS / WAAS corrections, plus the firmware version
  String firmware = commandGPS(PMTK_Q_RELEASE, PMTK_RELEASE_PREFIX);
  GPS_setupText = "balloon mode " + setGPS(PMTK_BALLOON_MODE, PMTK_BALLOON_MODE_ID)
    + ", SBAS " + setGPS(PMTK_ENABLE_SBAS, PMTK_SBAS_ID)
    + ", WAAS " + setGPS(PMTK_ENABLE_WAAS, PMTK_WAAS_ID)
    + ", firmware " + (firmware.length() > 0 ? firmware : String("no reply"));

  // Starting RockBlock serial, the first check runs in loop()
  RB_Serial.begin(RB_BAUD);
  RB.adjustStartupTimeout(RB_STARTUP_TIMEOUT_S);

  // Starting SD Card and BMPs
  retryParts();
  timer_retry = millis();
  timer_rb = millis() - DELAY_RB_MS; // First RockBLOCK check right away
}



void loop() {
  // Must run every time
  benchLoop();

  // Check the RockBLOCK
  if (millis() - timer_rb >= DELAY_RB_MS) {
    checkRB();
    timer_rb = millis();
  }
}



// Keeps logging while a RockBLOCK call is running
bool ISBDCallback() {
  benchLoop();
  return true;
}
