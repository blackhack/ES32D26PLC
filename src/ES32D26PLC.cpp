#include "ES32D26PLC.h"
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_wifi.h>

// The voltage and current inputs work the same way: value = raw voltage at the ESP32 pin * factor + offset.
// This is what differs between them. The limits are used to reject calibrations that are not believable.
struct AnalogInputType
{
    const char *unit;
    const int *pins;
    const char *factor_key; // Storage keys, the channel number is appended
    const char *offset_key;
    double default_factor;
    double min_factor;
    double max_factor;
    double max_offset;
    const char *calibration_hint;
};

static const AnalogInputType VOLTAGE_INPUT = {
    "V", voltageInputChannels, "vi_factors_", "vi_offsets_",
    ES32D26PLC::DEFAULT_VOLTAGE_FACTOR, 2.5, 10.0, 2.0,
    "Use 2 V or more. For two points, the low one first and at least 1.5 V apart. Channels 1 and 3 need Wi-Fi off."};

static const AnalogInputType CURRENT_INPUT = {
    "mA", currentInputChannels, "ii_factors_", "ii_offsets_",
    ES32D26PLC::DEFAULT_CURRENT_FACTOR, 5.0, 20.0, 3.0,
    "Use 4 mA or more. For two points, the low one first and at least 4 mA apart."};

// A disconnected input still reads around 0.14 V at the ADC, so the raw minimum has to be above that.
static constexpr double MIN_CALIBRATION_RAW_VOLTAGE = 0.25;
static constexpr double MIN_CALIBRATION_RAW_SPAN = 0.25; // Two-point only. Closer points turn ADC noise into a big error.

static constexpr int READ_SAMPLES = 16;
static constexpr int CALIBRATION_SAMPLES = 50;

// Below or above these, a 4-20 mA sensor is reporting a fault or the wire is broken (NAMUR NE 43).
static constexpr double LOOP_FAULT_LOW_MA = 3.6;
static constexpr double LOOP_FAULT_HIGH_MA = 21.0;

static bool isValidChannel(uint8_t channel)
{
    return channel >= 1 && channel <= 4;
}

// Also false for NAN and infinity
static bool isValidCalibration(const AnalogInputType &type, double factor, double offset)
{
    return factor >= type.min_factor && factor <= type.max_factor &&
           offset >= -type.max_offset && offset <= type.max_offset;
}

static bool isWifiStarted()
{
    int8_t power;
    return esp_wifi_get_max_tx_power(&power) == ESP_OK; // Fails if Wi-Fi is not initialized or not started
}

static void discardSerialInput()
{
    delay(50); // Let the rest of the line arrive, e.g. the LF of a CRLF
    while (Serial.available())
        Serial.read();
}

ES32D26PLC::ES32D26PLC()
{
}

void ES32D26PLC::begin(bool invert_input_logic)
{
    _invert_input_logic = invert_input_logic;
    
    // Keep the relay outputs disabled (OE is active LOW) until the shift register is cleared.
    // The level is set before pinMode so the pin never drives LOW in between.
    gpio_set_level((gpio_num_t)PIN_OE_74HC595, HIGH);
    pinMode(PIN_OE_74HC595, OUTPUT);

    pinMode(PIN_SER_74HC595, OUTPUT);
    pinMode(PIN_RCLK_74HC595, OUTPUT);
    pinMode(PIN_SRCLK_74HC595, OUTPUT);

    pinMode(PIN_QH_74HC165, INPUT);
    pinMode(PIN_CLK_74HC165, OUTPUT);
    pinMode(PIN_SH_74HC165, OUTPUT);

    clearAll(); // Initialize the relay state to all LOW
    ::digitalWrite(PIN_OE_74HC595, LOW); // Enable the output of the relays shift register

    // Load the analog input calibrations from storage
    loadCalibration(VOLTAGE_INPUT, _voltage_calibration);
    loadCalibration(CURRENT_INPUT, _current_calibration);
}

/* Relay Output Control */

void ES32D26PLC::digitalWrite(uint8_t channel, uint8_t value)
{
    if (channel < 1 || channel > 8)
        return;

    if (value == HIGH)
        _relay_byte_state |= (1 << (7 - (channel - 1)));
    else
        _relay_byte_state &= ~(1 << (7 - (channel - 1)));

    sendByteRelay();
}

void ES32D26PLC::byteWrite(uint8_t value)
{
    _relay_byte_state = value;
    sendByteRelay();
}

void ES32D26PLC::sendByteRelay() const
{
    ::digitalWrite(PIN_RCLK_74HC595, LOW);
    delayMicroseconds(1);

    for (int i = 0; i < 8; ++i)
    {
        ::digitalWrite(PIN_SER_74HC595, (_relay_byte_state & (1 << i)) ? HIGH : LOW);
        ::digitalWrite(PIN_SRCLK_74HC595, LOW);
        delayMicroseconds(1);
        ::digitalWrite(PIN_SRCLK_74HC595, HIGH);
        delayMicroseconds(1);
    }

    ::digitalWrite(PIN_RCLK_74HC595, HIGH);
}

uint8_t ES32D26PLC::digitalReadRelay(uint8_t channel) const
{
    if (channel < 1 || channel > 8)
        return LOW;

    return (_relay_byte_state & (1 << (7 - (channel - 1)))) ? HIGH : LOW;
}

uint8_t ES32D26PLC::byteReadRelay() const
{
    return _relay_byte_state;
}

/* Digital Inputs control */

uint8_t ES32D26PLC::digitalRead(uint8_t channel) const
{
    if (channel < 1 || channel > 8)
        return _invert_input_logic ? LOW : HIGH;

    uint8_t input_byte = byteRead();
    return (input_byte & (1 << (7 - (channel - 1)))) ? HIGH : LOW;
}

uint8_t ES32D26PLC::byteRead() const
{
    uint8_t input_byte = 0x00;

    ::digitalWrite(PIN_SH_74HC165, LOW);
    delayMicroseconds(1);
    ::digitalWrite(PIN_SH_74HC165, HIGH);
    delayMicroseconds(1);

    for (int i = 0; i < 8; ++i)
    {
        uint8_t bit = ::digitalRead(PIN_QH_74HC165);

        if (bit == HIGH)
            input_byte |= (1 << i);

        ::digitalWrite(PIN_CLK_74HC165, LOW);
        delayMicroseconds(1);
        ::digitalWrite(PIN_CLK_74HC165, HIGH);
        delayMicroseconds(1);
    }

    return _invert_input_logic ? ~input_byte : input_byte;
}

/* Analog Inputs Control */

double ES32D26PLC::readVoltage(uint8_t channel) const
{
    return readAnalogInput(VOLTAGE_INPUT, _voltage_calibration, channel);
}

double ES32D26PLC::readCurrent(uint8_t channel) const
{
    return readAnalogInput(CURRENT_INPUT, _current_calibration, channel);
}

double ES32D26PLC::readCurrentLoop(uint8_t channel, double value_at_4mA, double value_at_20mA) const
{
    double current = readCurrent(channel);

    // Written so that a NAN reading is rejected too
    if (!(current >= LOOP_FAULT_LOW_MA && current <= LOOP_FAULT_HIGH_MA))
        return NAN;

    return value_at_4mA + (current - 4.0) * (value_at_20mA - value_at_4mA) / 16.0;
}

double ES32D26PLC::rawCurrentRead(uint8_t channel) const
{
    return readRawVoltage(CURRENT_INPUT, channel, READ_SAMPLES);
}

void ES32D26PLC::CalibrateVoltageInputFactor(double ref_voltage, uint8_t channel)
{
    calibrateOnePoint(VOLTAGE_INPUT, _voltage_calibration, ref_voltage, channel);
}

void ES32D26PLC::CalibrateVoltageInputTwoPoint(double ref_low, double ref_high, uint8_t channel)
{
    calibrateTwoPoint(VOLTAGE_INPUT, _voltage_calibration, ref_low, ref_high, channel);
}

void ES32D26PLC::ClearFactors()
{
    clearCalibration(VOLTAGE_INPUT, _voltage_calibration);
}

void ES32D26PLC::CalibrateCurrentInputFactor(double ref_mA, uint8_t channel)
{
    calibrateOnePoint(CURRENT_INPUT, _current_calibration, ref_mA, channel);
}

void ES32D26PLC::CalibrateCurrentInputTwoPoint(double ref_low_mA, double ref_high_mA, uint8_t channel)
{
    calibrateTwoPoint(CURRENT_INPUT, _current_calibration, ref_low_mA, ref_high_mA, channel);
}

void ES32D26PLC::ClearCurrentFactors()
{
    clearCalibration(CURRENT_INPUT, _current_calibration);
}

/* Shared by the voltage and current inputs */

double ES32D26PLC::readRawVoltage(const AnalogInputType &type, uint8_t channel, int samples, uint32_t sample_delay_ms)
{
    if (!isValidChannel(channel))
        return NAN;

    const int pin = type.pins[channel - 1];

    // GPIO14 and GPIO27 (voltage channels 1 and 3) are on ADC2, which can't be read while Wi-Fi is running.
    // A failed read would otherwise look like a real voltage.
    if ((pin == 14 || pin == 27) && isWifiStarted())
        return NAN;

    // The ESP32 ADC is noisy, so average several readings
    uint32_t sum = 0;
    for (int i = 0; i < samples; i++)
    {
        sum += analogReadMilliVolts(pin);
        if (sample_delay_ms > 0)
            delay(sample_delay_ms);
    }

    return sum / 1000.0 / samples;
}

double ES32D26PLC::readAnalogInput(const AnalogInputType &type, const AnalogCalibration *calibration, uint8_t channel)
{
    if (!isValidChannel(channel))
        return NAN;

    return readRawVoltage(type, channel, READ_SAMPLES) * calibration[channel - 1].factor + calibration[channel - 1].offset;
}

double ES32D26PLC::promptRawVoltage(const AnalogInputType &type, double reference, uint8_t channel)
{
    discardSerialInput(); // Old input must not count as pressing Enter

    Serial.printf("Connect %.2f %s to channel %u\n", reference, type.unit, channel);
    Serial.println("Press Enter when ready...");

    // Wait for Enter or any key
    while (!Serial.available())
        delay(10);
    discardSerialInput();

    // Spread over 100 ms, so that 50 Hz and 60 Hz mains noise averages out
    return readRawVoltage(type, channel, CALIBRATION_SAMPLES, 2);
}

void ES32D26PLC::calibrateOnePoint(const AnalogInputType &type, AnalogCalibration *calibration, double reference, uint8_t channel)
{
    if (!isValidChannel(channel))
        return;

    double raw = promptRawVoltage(type, reference, channel);
    double factor = reference / raw;

    // Written so that a NAN reading is rejected too
    bool valid = raw >= MIN_CALIBRATION_RAW_VOLTAGE && isValidCalibration(type, factor, 0.0);

    Serial.printf("Raw voltage: %.3f V, calculated factor: %.3f\n", raw, factor);
    finishCalibration(type, calibration, channel, {factor, 0.0}, valid); // One point can't tell the offset
}

void ES32D26PLC::calibrateTwoPoint(const AnalogInputType &type, AnalogCalibration *calibration, double ref_low, double ref_high, uint8_t channel)
{
    if (!isValidChannel(channel))
        return;

    double raw_low = promptRawVoltage(type, ref_low, channel);
    double raw_high = promptRawVoltage(type, ref_high, channel);

    // Line through both points
    double factor = (ref_high - ref_low) / (raw_high - raw_low);
    double offset = ref_low - raw_low * factor;

    // Written so that NAN readings are rejected too
    bool valid = raw_low >= MIN_CALIBRATION_RAW_VOLTAGE && raw_high - raw_low >= MIN_CALIBRATION_RAW_SPAN &&
                 isValidCalibration(type, factor, offset);

    Serial.printf("Raw voltages: %.3f V and %.3f V, calculated factor: %.3f, offset: %.3f %s\n", raw_low, raw_high, factor, offset, type.unit);
    finishCalibration(type, calibration, channel, {factor, offset}, valid);
}

void ES32D26PLC::finishCalibration(const AnalogInputType &type, AnalogCalibration *calibration, uint8_t channel, AnalogCalibration result, bool valid)
{
    if (!valid)
    {
        Serial.println("Calibration failed, nothing changed. Check the wiring and the reference.");
        Serial.println(type.calibration_hint);
        return;
    }

    calibration[channel - 1] = result;
    saveCalibration(type, calibration);
    Serial.println("Calibration saved.");
}

void ES32D26PLC::clearCalibration(const AnalogInputType &type, AnalogCalibration *calibration)
{
    for (int i = 0; i < 4; i++)
        calibration[i] = {type.default_factor, 0.0};
    saveCalibration(type, calibration);
}

void ES32D26PLC::loadCalibration(const AnalogInputType &type, AnalogCalibration *calibration)
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", true);

    for (int i = 1; i <= 4; i++)
    {
        double factor = preferences.getDouble((String(type.factor_key) + i).c_str(), type.default_factor);
        double offset = preferences.getDouble((String(type.offset_key) + i).c_str(), 0.0); // Not stored by older versions

        // Ignore bad stored values. The two belong together, so both go back to default.
        if (isValidCalibration(type, factor, offset))
            calibration[i - 1] = {factor, offset};
        else
            calibration[i - 1] = {type.default_factor, 0.0};
    }

    preferences.end();
}

void ES32D26PLC::saveCalibration(const AnalogInputType &type, const AnalogCalibration *calibration)
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", false);

    for (int i = 1; i <= 4; i++)
    {
        preferences.putDouble((String(type.factor_key) + i).c_str(), calibration[i - 1].factor);
        preferences.putDouble((String(type.offset_key) + i).c_str(), calibration[i - 1].offset);
    }

    preferences.end();
}

/* Utilities functions not part of the main logic */

uint8_t ES32D26PLC::reverseByte(uint8_t b)
{
    uint8_t result = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (b & (1 << i))
            result |= (1 << (7 - i));
    }
    return result;
}

String ES32D26PLC::byteToStr(uint8_t value)
{
    String result = "";
    for (int i = 7; i >= 0; --i)
    {
        if (value & (1 << i))
            result += '1';
        else
            result += '0';
    }
    return result;
}

ES32D26PLC ES32D26;