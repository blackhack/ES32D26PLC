#ifndef ES32D26PLC_H
#define ES32D26PLC_H

#include <Arduino.h>

#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "ES32D26PLC: the ES32D26 board only works with the original ESP32. Select an ESP32 board, not an S2, S3, C3 or other model."
#endif

/* RELAY OUTPUTS SHIFT REGISTER PINS*/
constexpr uint8_t PIN_SER_74HC595 = 12;
constexpr uint8_t PIN_OE_74HC595 = 13;
constexpr uint8_t PIN_RCLK_74HC595 = 23;
constexpr uint8_t PIN_SRCLK_74HC595 = 22;
// PIN_SRCLR_74HC595 = Always HIGH, is connected to 3.3V;

/* DIGITAL INPUTS SHIFT REGISTER PINS */
constexpr uint8_t PIN_QH_74HC165 = 15;
constexpr uint8_t PIN_CLK_74HC165 = 2;
constexpr uint8_t PIN_SH_74HC165 = 0;

const int voltageInputChannels[4] =
    {
        14, // Channel 1
        33, // Channel 2
        27, // Channel 3
        32  // Channel 4
};

const int currentInputChannels[4] =
    {
        34, // Channel 1
        39, // Channel 2
        35, // Channel 3
        36  // Channel 4
};

struct AnalogInputType; // Internal, see ES32D26PLC.cpp

class ES32D26PLC
{
public:
    static constexpr double DEFAULT_VOLTAGE_FACTOR = 5.0;
    static constexpr double DEFAULT_CURRENT_FACTOR = 1000.0 / 91.0; // mA per volt, the inputs have a 91 ohm shunt resistor

    ES32D26PLC();

    void begin(bool invert_input_logic = false);

    /* Relay Output Control */
    void digitalWrite(uint8_t channel, uint8_t value);
    void byteWrite(uint8_t value);
    void clearAll() { byteWrite(0x00); }

    // These functions return the known state of the relays, not the digital inputs.
    uint8_t digitalReadRelay(uint8_t channel) const;
    uint8_t byteReadRelay() const;

    /* Digital Inputs control */
    uint8_t digitalRead(uint8_t channel) const;
    uint8_t byteRead() const;

    /* Analog Inputs Control */
    // Returns NAN if the channel can't be read: invalid channel, or channels 1 and 3 while Wi-Fi is running (they are on ADC2).
    double readVoltage(uint8_t channel) const;
    // Interactive, they wait for input on Serial. Keep the previous calibration if the result is not believable.
    void CalibrateVoltageInputFactor(double ref_voltage, uint8_t channel);
    void CalibrateVoltageInputTwoPoint(double ref_low, double ref_high, uint8_t channel); // Also corrects the offset, more accurate
    void ClearFactors(); // Resets all voltage input factors to default (5.0) and offsets to 0

    /* Current inputs, 0/4-20 mA. All of them work with Wi-Fi on. */
    double readCurrent(uint8_t channel) const; // In mA. Returns NAN if the channel is invalid.
    // Reads a 4-20 mA sensor in its own units, e.g. readCurrentLoop(1, 0, 10) for a 0-10 bar sensor.
    // Returns NAN if the wire is broken or the sensor reports a fault (below 3.6 mA or above 21 mA).
    double readCurrentLoop(uint8_t channel, double value_at_4mA, double value_at_20mA) const;
    double rawCurrentRead(uint8_t channel) const; // Voltage at the ESP32 pin, without calibration. Useful to check the wiring.
    // Interactive, same as the voltage ones
    void CalibrateCurrentInputFactor(double ref_mA, uint8_t channel);
    void CalibrateCurrentInputTwoPoint(double ref_low_mA, double ref_high_mA, uint8_t channel); // Also corrects the offset, more accurate
    void ClearCurrentFactors(); // Resets all current input calibrations to default

private:
    void sendByteRelay() const;

    /* Shared by the voltage and current inputs */
    struct AnalogCalibration
    {
        double factor;
        double offset;
    };

    static double readRawVoltage(const AnalogInputType &type, uint8_t channel, int samples, uint32_t sample_delay_ms = 0);
    static double readAnalogInput(const AnalogInputType &type, const AnalogCalibration *calibration, uint8_t channel);
    static double promptRawVoltage(const AnalogInputType &type, double reference, uint8_t channel); // Asks for the reference on Serial
    static void calibrateOnePoint(const AnalogInputType &type, AnalogCalibration *calibration, double reference, uint8_t channel);
    static void calibrateTwoPoint(const AnalogInputType &type, AnalogCalibration *calibration, double ref_low, double ref_high, uint8_t channel);
    static void finishCalibration(const AnalogInputType &type, AnalogCalibration *calibration, uint8_t channel, AnalogCalibration result, bool valid);
    static void clearCalibration(const AnalogInputType &type, AnalogCalibration *calibration);
    static void loadCalibration(const AnalogInputType &type, AnalogCalibration *calibration);
    static void saveCalibration(const AnalogInputType &type, const AnalogCalibration *calibration);

    uint8_t _relay_byte_state = 0x00;
    bool _invert_input_logic = false; // If true, HIGH will be read as LOW and vice versa, only for digitalRead and byteRead

    // value = raw voltage at the pin * factor + offset
    AnalogCalibration _voltage_calibration[4] = {
        {DEFAULT_VOLTAGE_FACTOR, 0.0}, {DEFAULT_VOLTAGE_FACTOR, 0.0}, {DEFAULT_VOLTAGE_FACTOR, 0.0}, {DEFAULT_VOLTAGE_FACTOR, 0.0}};
    AnalogCalibration _current_calibration[4] = {
        {DEFAULT_CURRENT_FACTOR, 0.0}, {DEFAULT_CURRENT_FACTOR, 0.0}, {DEFAULT_CURRENT_FACTOR, 0.0}, {DEFAULT_CURRENT_FACTOR, 0.0}};

    /* Utilities functions not part of the main logic */
public:
    uint8_t reverseByte(uint8_t b); // Reverses the bits in a byte, e.g., 0b00001111 becomes 0b11110000
    String byteToStr(uint8_t value); // Returns a string representation of the byte without removing leading zeros, e.g., 00001111 instead of just 1111

};

extern ES32D26PLC ES32D26;

#endif // ES32D26PLC_H