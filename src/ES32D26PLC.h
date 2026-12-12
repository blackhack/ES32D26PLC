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

class ES32D26PLC
{
public:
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

private:
    void sendByteRelay() const;

    double rawVoltageRead(uint8_t channel) const;
    double promptRawVoltage(double ref_voltage, uint8_t channel) const; // Asks for the reference on Serial, returns the averaged raw voltage
    void LoadInputFactors();
    void SaveInputFactors();

    uint8_t _relay_byte_state = 0x00;
    bool _invert_input_logic = false; // If true, HIGH will be read as LOW and vice versa, only for digitalRead and byteRead
    double _voltage_input_factors[4] = {5.0, 5.0, 5.0, 5.0}; // Default factors for voltage calibration
    double _voltage_input_offsets[4] = {0.0, 0.0, 0.0, 0.0}; // In volts, voltage = raw * factor + offset

    /* Utilities functions not part of the main logic */
public:
    uint8_t reverseByte(uint8_t b); // Reverses the bits in a byte, e.g., 0b00001111 becomes 0b11110000
    String byteToStr(uint8_t value); // Returns a string representation of the byte without removing leading zeros, e.g., 00001111 instead of just 1111

};

extern ES32D26PLC ES32D26;

#endif // ES32D26PLC_H