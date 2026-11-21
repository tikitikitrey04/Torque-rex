// Standalone sensor test; built only by the loadcell-test environment.
// See README.md in this directory for wiring, commands, and calibration.
#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <Wire.h>
#include <SparkFun_Qwiic_Scale_NAU7802_Arduino_Library.h>

namespace {
constexpr uint8_t ADDRESS = 0x2A;
constexpr uint8_t TARE_SAMPLES = 32;
constexpr double GRAVITY_M_S2 = 9.8036;
NAU7802 scale;
bool ready = false;
bool tared = false;
uint8_t tareRemaining = 0;
int64_t tareSum = 0;
int32_t zeroOffset = 0;
uint32_t lastSample = 0;
uint32_t lastPrint = 0;
double countsPerNewton = 0;
double calibrationGrams = 0;
uint8_t calibrationRemaining = 0;
int64_t calibrationSum = 0;
char calibrationInput[32] = {};
uint8_t calibrationLength = 0;
bool readingCalibration = false;
bool calibrationOverflow = false;

void readCommands() {
    while (Serial.available()) {
        const char command = Serial.read();
        if (readingCalibration) {
            if (command == '\n' || command == '\r') {
                readingCalibration = false;
                calibrationInput[calibrationLength] = '\0';
                char* end;
                const double grams = strtod(calibrationInput, &end);
                while (*end == ' ' || *end == '\t') ++end;
                if (calibrationOverflow || end == calibrationInput || *end ||
                    !isfinite(grams) || grams <= 0 || !tared || tareRemaining) {
                    Serial.println("ERROR: Tare first, then send c<positive grams> followed by Enter (e.g. c100).");
                    continue;
                }
                calibrationGrams = grams;
                calibrationSum = 0;
                calibrationRemaining = TARE_SAMPLES;
                Serial.println("Calibrating: keep the known mass still (32 samples)...");
            } else if (calibrationLength < sizeof(calibrationInput) - 1) {
                calibrationInput[calibrationLength++] = command;
            } else {
                calibrationOverflow = true;
            }
        } else if (command == 'c' || command == 'C') {
            readingCalibration = true;
            calibrationLength = 0;
            calibrationOverflow = false;
        } else if (command == 't' || command == 'T') {
            calibrationRemaining = 0;
            tareSum = 0;
            tareRemaining = TARE_SAMPLES;
            Serial.println("Taring: keep the unloaded cell still...");
        }
    }
}

void scanBus() {
    Serial.println("Scanning I2C...");
    unsigned found = 0;
    for (uint8_t address = 1; address < 127; ++address) {
        Wire.beginTransmission(address);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  Found 0x%02X%s\n", address,
                          address == ADDRESS ? " (expected NAU7802)" : "");
            ++found;
        }
    }
    if (!found) Serial.println("No I2C devices found; check power, ground, SDA and SCL.");
}

// Reject incomplete I2C transactions instead of displaying them as samples.
bool readRaw(int32_t& raw) {
    Wire.beginTransmission(ADDRESS);
    Wire.write(NAU7802_ADCO_B2);
    if (Wire.endTransmission(false) != 0 ||
        Wire.requestFrom(ADDRESS, uint8_t(3)) != 3) return false;
    uint32_t value = uint32_t(Wire.read()) << 16;
    value |= uint32_t(Wire.read()) << 8;
    value |= uint32_t(Wire.read());
    raw = (value & 0x800000) ? int32_t(value) - 0x1000000 : int32_t(value);
    return true;
}
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    Serial.println("\n=== NAU7802 load cell test ===");
    Serial.printf("SDA: GPIO %d, SCL: GPIO %d, expected address: 0x%02X\n",
                  LOADCELL_SDA_PIN, LOADCELL_SCL_PIN, ADDRESS);
    if (!Wire.begin(LOADCELL_SDA_PIN, LOADCELL_SCL_PIN, 100000)) {
        Serial.println("ERROR: I2C initialization failed. Reset to retry.");
        return;
    }
    Wire.setTimeOut(50);
    scanBus();
    if (!scale.begin(Wire)) {
        Serial.println("ERROR: NAU7802 initialization failed at 0x2A. Check wiring and reset to retry.");
        return;
    }
    if (!scale.setChannel(NAU7802_CHANNEL_1) ||
        !scale.setGain(NAU7802_GAIN_128) ||
        !scale.setSampleRate(NAU7802_SPS_80) || !scale.calibrateAFE()) {
        Serial.println("ERROR: NAU7802 configuration/AFE calibration failed. Reset to retry.");
        return;
    }
    ready = true;
    lastSample = millis();
    Serial.println("Channel 1, gain 128, 80 samples/s; output about 10 times/s.");
    Serial.println("Remove load and send 't' to tare (32 samples). Tare is lost on reset.");
    Serial.println("Then apply a known mass and send c<grams> followed by Enter (e.g. c100).");
    Serial.println("Calibrated output is grams using gravity 9.8036 m/s^2. Calibration is lost on reset.");
}

void loop() {
    if (!ready) {
        delay(10);
        return;
    }
    readCommands();
    const uint32_t now = millis();
    if (scale.available()) {
        int32_t raw;
        if (!readRaw(raw)) {
            Serial.println("ERROR: ADC read failed; sample discarded. Send 't' again if taring.");
            tareRemaining = 0;
            calibrationRemaining = 0;
        } else {
            lastSample = now;
            if (tareRemaining) {
                tareSum += raw;
                if (--tareRemaining == 0) {
                    zeroOffset = int32_t(tareSum / TARE_SAMPLES);
                    tared = true;
                    Serial.printf("Tare complete: zero=%ld counts\n", long(zeroOffset));
                }
            } else if (calibrationRemaining) {
                calibrationSum += raw;
                if (--calibrationRemaining == 0) {
                    const double netCounts = double(calibrationSum) / TARE_SAMPLES - zeroOffset;
                    const double forceNewtons = calibrationGrams / 1000.0 * GRAVITY_M_S2;
                    const double factor = netCounts / forceNewtons;
                    if (fabs(netCounts) < 1.0 || !isfinite(factor) || factor == 0) {
                        Serial.println("ERROR: Invalid calibration; apply a known mass and retry.");
                    } else {
                        countsPerNewton = factor;
                        Serial.printf("Calibration complete: %.3f g, gravity %.4f m/s^2\n",
                                      calibrationGrams, GRAVITY_M_S2);
                    }
                }
            }
            if (now - lastPrint >= 100) {
                lastPrint = now;
                Serial.printf("raw=%ld", long(raw));
                if (tared) Serial.printf("  net=%ld", long(raw - zeroOffset));
                if (tared && countsPerNewton != 0 && !tareRemaining && !calibrationRemaining) {
                    const double forceNewtons = double(raw - zeroOffset) / countsPerNewton;
                    const double grams = forceNewtons / GRAVITY_M_S2 * 1000.0;
                    Serial.printf("  mass=%.3f g", grams);
                }
                if (raw == -8388608 || raw == 8388607) Serial.print("  SATURATED");
                Serial.println();
            }
        }
    }
    if (now - lastSample >= 2000) {
        Serial.println("ERROR: No valid ADC sample for 2 seconds; check wiring. Send 't' again if taring.");
        tareRemaining = 0;
        calibrationRemaining = 0;
        lastSample = now;
    }
    delay(1);
}
