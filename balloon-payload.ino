#include <SoftwareSerial.h>

#include <IridiumSBD.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BMP3XX.h>
#include <Adafruit_BNO055.h>
#include <Adafruit_GPS.h>
#include "SD.h"
#include "Wire.h"



#define DELAY_SENSORS 4
#define DELAY_RB_SEND 60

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

#define GPS_REPLY_WAIT_MS 1500 // Time to wait for the GPS to answer a command
#define PMTK_BALLOON_MODE "$PMTK886,3*2B" // Keeps the GPS working up to 80 km
#define PMTK_BALLOON_MODE_ID "886"
#define PMTK_SBAS_ID "313" // Command ID of PMTK_ENABLE_SBAS
#define PMTK_WAAS_ID "301" // Command ID of PMTK_ENABLE_WAAS
#define PMTK_ACK_PREFIX "$PMTK001,"
#define PMTK_ACK_ACCEPTED '3'
#define PMTK_ACK_FAILED '2'
#define PMTK_ACK_UNSUPPORTED '1'

#define BNO_ADDR 0x28 // BNO055 IMU
#define BNO_SENSOR_ID 55 // ID the BNO055 library tags readings with
#define BNO_DECIMALS 2 // Decimal places for BNO055 readings on SD
#define BNO_NO_READING NAN // Shown as nan until the BNO055 reads
#define BNO_CAL_FILE "bno_cal.txt" // Saved by bno-cal.ino
#define BNO_CAL_VALUES 11 // Numbers in a saved calibration





struct MessagePayload {
  int time_HHMM, time_SS;
  float BMPi_P_Pa = -1, BMPi_T_degC = -1, BMPi_h_m = -1;
  float BMPe_P_Pa = -1, BMPe_T_degC = -1, BMPe_h_m = -1;
  float GPS_lat_deg = 0, GPS_lon_deg = 0, GPS_alt_m = -1;

  // BNO055 orientation, motion and magnetic field
  float BNO_heading_deg = BNO_NO_READING, BNO_roll_deg = BNO_NO_READING, BNO_pitch_deg = BNO_NO_READING;
  float BNO_ax_mps2 = BNO_NO_READING, BNO_ay_mps2 = BNO_NO_READING, BNO_az_mps2 = BNO_NO_READING; // Acceleration incl. gravity
  float BNO_gx_dps = BNO_NO_READING, BNO_gy_dps = BNO_NO_READING, BNO_gz_dps = BNO_NO_READING; // Rotation rate
  float BNO_mx_uT = BNO_NO_READING, BNO_my_uT = BNO_NO_READING, BNO_mz_uT = BNO_NO_READING; // Magnetic field
  float BNO_T_degC = BNO_NO_READING;
  uint8_t BNO_cal_sys = 0, BNO_cal_gyro = 0, BNO_cal_accel = 0, BNO_cal_mag = 0; // 0 to 3, 3 is calibrated

  int lastSigQ = 0;
  bool attemptedSendFrame = false, sentFrame = false;

  const char* RB_format = "T,LAT,LON,h,hi,he,Ti,Te,Pi,Pe,Q";
  const char* constructRB() {
    String output = ""
      + String(time_HHMM) + ","
      + String(GPS_lat_deg, 4) + ","
      + String(GPS_lon_deg, 4) + ","
      + String(GPS_alt_m, 0) + ","
      + String(BMPi_h_m, 0) + ","
      + String(BMPe_h_m, 0) + ","
      + String(BMPi_T_degC, 1) + ","
      + String(BMPe_T_degC, 0) + ","
      + String(BMPi_P_Pa/1000, 1) + ","
      + String(BMPe_P_Pa/1000, 0) + ","
      + String(lastSigQ);
    return output.c_str();
  }

  const char* SD_format = "T,LAT,LON,h_gps,h_bmpi,h_bmpe,T_bmpi,T_bmpe,P_bmpi,P_bmpe,RBQ,RB_status,"
                          "heading,roll,pitch,ax,ay,az,gx,gy,gz,mx,my,mz,T_bno,BNO_cal\n";
  const char* constructSD() {
    String output = ""
      + String(time_HHMM) + (time_SS<10 ? "0" : "") + String(time_SS) + ","
      + String(GPS_lat_deg, 6) + ","
      + String(GPS_lon_deg, 6) + ","
      + String(GPS_alt_m, 2) + ","
      + String(BMPi_h_m, 2) + ","
      + String(BMPe_h_m, 2) + ","
      + String(BMPi_T_degC, 2) + ","
      + String(BMPe_T_degC, 2) + ","
      + String(BMPi_P_Pa/1000, 2) + ","
      + String(BMPe_P_Pa/1000, 2) + ","
      + String(lastSigQ) + ","
      + (attemptedSendFrame ? (sentFrame ? "1" : "-1") : "0")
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
    return output.c_str();
  }

  void resetFrameSendStatus() {
    sentFrame = false;
  }
};



SoftwareSerial GPS_Serial(UART0_TX, UART0_RX); // GPS sends on UART0_TX, so the Pico receives there
Adafruit_GPS GPS(&GPS_Serial);

SoftwareSerial RB_Serial(UART1_RX, UART1_TX);
IridiumSBD RB(RB_Serial);
int err;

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

MessagePayload msg;

void readBMPi() {
  if (!bmpi.performReading()) return; // keep the last good values
  msg.BMPi_P_Pa = bmpi.pressure;
  msg.BMPi_T_degC = bmpi.temperature;
  // Same formula and 1013.25 hPa sea level as the BMP280's readAltitude()
  msg.BMPi_h_m = 44330.0 * (1.0 - pow(bmpi.pressure / 101325.0, 0.1903));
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

#define TIME_CORRECTION_HH -7
#define TIME_CORRECTION_MM 0
void readGPS() {
  if (!GPS.fix) return;
  // GPS.PDOP
  // GPS.HDOP
  // GPS.satellites
  msg.time_HHMM =
    ((GPS.hour + 24 + TIME_CORRECTION_HH) % 24) * 100
    + ((GPS.minute + 60 + TIME_CORRECTION_MM) % 60);
  msg.time_SS = GPS.seconds;
  int latdeg = GPS.latitude / 100;
  int londeg = GPS.longitude / 100;
  msg.GPS_lat_deg = (latdeg + (GPS.latitude - 100 * latdeg) / 60) * (GPS.lat == 'S' ? -1 : 1);
  msg.GPS_lon_deg = (londeg + (GPS.longitude - 100 * londeg) / 60) * (GPS.lon == 'W' ? -1 : 1);
  msg.GPS_alt_m = GPS.altitude;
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

void writeSD() {
  file.write(msg.constructSD());
  file.flush();

  msg.resetFrameSendStatus();
}

void sendRBformat() {
  int sigQ;
  err = RB.getSignalQuality(sigQ);
  if (err != ISBD_SUCCESS) msg.lastSigQ = 0;
  else msg.lastSigQ = sigQ;

  msg.attemptedSendFrame = true; // Marks that the frame-send was attempted

  err = RB.sendSBDText(msg.RB_format);
  if (err == ISBD_SUCCESS) {
    Serial.println("Sent successfully");
    msg.sentFrame = true;
  } else Serial.println("Failed to send msg");
  
  msg.attemptedSendFrame = false;
}

void sendRB() {
  int sigQ;
  err = RB.getSignalQuality(sigQ);
  if (err != ISBD_SUCCESS) msg.lastSigQ = 0;
  else msg.lastSigQ = sigQ;

  msg.attemptedSendFrame = true; // Marks that the frame-send was attempted

  err = RB.sendSBDText(msg.constructRB());
  if (err == ISBD_SUCCESS) {
    Serial.println("Sent successfully");
    msg.sentFrame = true;
  } else Serial.println("Failed to send msg");
  
  msg.attemptedSendFrame = false;
}

void setup() {
  // Start comms on I2C0, SPI0, Serial (USB)
  Wire.setSDA(I2C0_SDA);
  Wire.setSCL(I2C0_SCL);
  Wire.begin();
  
  Serial.begin(9600);
  delay(5000);

  SPI.setSCK(SPI0_SCK);
  SPI.setMISO(SPI0_MI);
  SPI.setMOSI(SPI0_MO);

  // Starting SD Card

  usingSD = SD.begin(SD_CS);
  if (usingSD) {
    file = SD.open("flight.csv", FILE_WRITE);
    if (!file) usingSD = false;
    else {
      file.write(msg.SD_format);
      file.flush();
    }
  }

  // Starting GPS

  usingGPS = GPS.begin(9600);
  if (usingGPS) {
    GPS.sendCommand(PMTK_SET_NMEA_OUTPUT_RMCGGA);
    GPS.sendCommand(PMTK_SET_NMEA_UPDATE_1HZ); // 1 Hz update rate
    GPS.sendCommand(PGCMD_ANTENNA);

    // Balloon mode for altitudes above 18 km, and SBAS / WAAS corrections
    Serial.println("GPS balloon mode " + setGPS(PMTK_BALLOON_MODE, PMTK_BALLOON_MODE_ID));
    Serial.println("GPS SBAS " + setGPS(PMTK_ENABLE_SBAS, PMTK_SBAS_ID));
    Serial.println("GPS WAAS " + setGPS(PMTK_ENABLE_WAAS, PMTK_WAAS_ID));
  } else Serial.println("GPS failed");

  // Starting Internal & External BMP sensors

  unsigned int bmpstatus;

  usingBMPi = bmpi.begin_I2C(0x77, &Wire);
  if (usingBMPi) {
    // Same settings as the external BMP280 below
    bmpi.setTemperatureOversampling(BMP3_OVERSAMPLING_2X);
    bmpi.setPressureOversampling(BMP3_OVERSAMPLING_16X);
    bmpi.setIIRFilterCoeff(BMP3_IIR_FILTER_COEFF_15);
    bmpi.setOutputDataRate(BMP3_ODR_50_HZ);
  } else Serial.println("Internal BMP failed");

  // v v v v v v v v
  // COMMENT TO IGNORE EXTERNAL BMP
  bmpstatus = bmpe.begin(0x76);
  usingBMPe = bool(bmpstatus);
  if (usingBMPe) {
    bmpe.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                    Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                    Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                    Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                    Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */
  } else Serial.println("External BMP failed");
  // ^ ^ ^ ^ ^ ^ ^ ^

  // Starting BNO055 IMU with full sensor fusion
  usingBNO = bno.begin(OPERATION_MODE_NDOF);
  if (!usingBNO) {
    Serial.println("BNO failed");
  }

  // Load the BNO055 calibration saved by bno-cal.ino
  if (usingBNO && usingSD && loadBNOCal()) {
    Serial.println("BNO calibration loaded");
  } else if (usingBNO) {
    Serial.println("No BNO calibration on SD");
  }

  // Starting RockBlock (after all sensors)

  pinMode(LED_BUILTIN, OUTPUT);
  RB_Serial.begin(19200);
  RB.adjustStartupTimeout(20);
  RB.adjustSendReceiveTimeout(2 * DELAY_RB_SEND);

  startRB();
}

// Tries to start the RockBlock. On failure, logging carries on and loop()
// retries every DELAY_RB_SEND seconds. The LED stays on while RB is down.
// Sensors keep logging during the attempt through ISBDCallback().
bool startRB() {
  err = RB.begin();
  if (err != ISBD_SUCCESS) {
    Serial.println("RB failed; continuing without it, will retry");
    digitalWrite(LED_BUILTIN, HIGH);
    return false;
  }
  digitalWrite(LED_BUILTIN, LOW);
  usingRB = true;
  sendRBformat();
  return true;
  }


long timer_sensors = -1000 * DELAY_SENSORS;
long timer_rb = -1000 * DELAY_RB_SEND;
void sensorLoop() {
  char c = usingGPS ? GPS.read() : 0;
  if (usingGPS && GPS.newNMEAreceived()) GPS.parse(GPS.lastNMEA());

  if (millis() - timer_sensors > DELAY_SENSORS * 1000) {
    timer_sensors = millis();
    if (usingBMPi) readBMPi();
    if (usingBMPe) readBMPe();
    if (usingBNO) {
      readBNO();
    }
    if (usingGPS) readGPS();
    if (usingSD) writeSD();
    Serial.print(msg.constructSD());
  }
}





void loop() {
  // Must run every time
  sensorLoop();

  if (millis() - timer_rb > DELAY_RB_SEND * 1000) {
    timer_rb = millis();
    if (usingRB) sendRB();
    else startRB();
  }
}

bool ISBDCallback() {
  sensorLoop();
  return true;
}
