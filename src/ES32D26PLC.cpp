#include "ES32D26PLC.h"
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_wifi.h>

// Limits for a believable calibration. The default factor is 5.0.
// A disconnected input still reads around 0.14 V at the ADC, so the raw minimum has to be above that.
static constexpr double MIN_CALIBRATION_RAW_VOLTAGE = 0.25;
static constexpr double MIN_VOLTAGE_FACTOR = 2.5;
static constexpr double MAX_VOLTAGE_FACTOR = 10.0;
static constexpr double MIN_CALIBRATION_RAW_SPAN = 0.25; // Two-point only. Closer points turn ADC noise into a big error.
static constexpr double MAX_VOLTAGE_OFFSET = 2.0;

// Also false for NAN and infinity
static bool isValidVoltageFactor(double factor)
{
    return factor >= MIN_VOLTAGE_FACTOR && factor <= MAX_VOLTAGE_FACTOR;
}

static bool isValidVoltageOffset(double offset)
{
    return offset >= -MAX_VOLTAGE_OFFSET && offset <= MAX_VOLTAGE_OFFSET;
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

// The voltage and current outputs use the same pins and work the same way: output = DAC level (0-255) * factor + offset.
// This is what differs between them. The limits are used to reject calibrations that are not believable.
struct AnalogOutputType
{
    const char *name;
    const char *unit;
    const char *factor_key; // Storage keys, the channel number is appended
    const char *offset_key;
    double max_value;
    double default_factor;
    double default_offset;
    double min_factor;
    double max_factor;
    double max_offset;
};

static const AnalogOutputType VOLTAGE_OUTPUT = {
    "Vo", "V", "vo_factors_", "vo_offsets_", 10.0,
    ES32D26PLC::DEFAULT_VO_FACTOR, ES32D26PLC::DEFAULT_VO_OFFSET, 0.025, 0.055, 1.5};

static const AnalogOutputType CURRENT_OUTPUT = {
    "Io", "mA", "io_factors_", "io_offsets_", 20.0,
    ES32D26PLC::DEFAULT_IO_FACTOR, ES32D26PLC::DEFAULT_IO_OFFSET, 0.05, 0.11, 3.0};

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

    for (int pin : analogOutputPins)
        dacWrite(pin, 0); // Start with the analog outputs at their minimum

    loadOutputCalibration(VOLTAGE_OUTPUT, _vo_calibration);
    loadOutputCalibration(CURRENT_OUTPUT, _io_calibration);

    clearAll(); // Initialize the relay state to all LOW
    ::digitalWrite(PIN_OE_74HC595, LOW); // Enable the output of the relays shift register

    LoadInputFactors(); // Load voltage input calibration factors from storage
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

/* Analog Outputs Control */

// Away from both ends, where the DAC is less linear
static constexpr uint8_t CALIBRATION_LEVEL_LOW = 51;   // 20%
static constexpr uint8_t CALIBRATION_LEVEL_HIGH = 204; // 80%

static bool isValidOutputChannel(uint8_t channel)
{
    return channel == 1 || channel == 2;
}

// Also false for NAN and infinity
static bool isValidOutputCalibration(const AnalogOutputType &type, double factor, double offset)
{
    return factor >= type.min_factor && factor <= type.max_factor &&
           offset >= -type.max_offset && offset <= type.max_offset;
}

// Waits for a number typed on Serial. It ends with Enter, or after 3 seconds without typing for monitors that don't send the line ending.
static double readSerialNumber()
{
    String text;
    uint32_t last_char_time = 0;

    while (true)
    {
        if (Serial.available())
        {
            char c = Serial.read();
            if (c != '\n' && c != '\r')
            {
                text += c;
                last_char_time = millis();
            }
            else if (text.length() > 0)
                break;
        }
        else
        {
            if (text.length() > 0 && millis() - last_char_time > 3000)
                break;
            delay(10);
        }
    }

    text.replace(',', '.'); // Accept a decimal comma
    return text.toDouble(); // 0 if it's not a number
}

void ES32D26PLC::writeVoltage(uint8_t channel, double volts)
{
    writeAnalogOutput(VOLTAGE_OUTPUT, _vo_calibration, channel, volts);
}

void ES32D26PLC::writeCurrent(uint8_t channel, double mA)
{
    writeAnalogOutput(CURRENT_OUTPUT, _io_calibration, channel, mA);
}

void ES32D26PLC::CalibrateVoltageOutput(uint8_t channel)
{
    calibrateOutput(VOLTAGE_OUTPUT, _vo_calibration, channel);
}

void ES32D26PLC::CalibrateCurrentOutput(uint8_t channel)
{
    calibrateOutput(CURRENT_OUTPUT, _io_calibration, channel);
}

void ES32D26PLC::ClearOutputCalibration()
{
    for (int i = 0; i < 2; i++)
    {
        _vo_calibration[i] = {DEFAULT_VO_FACTOR, DEFAULT_VO_OFFSET};
        _io_calibration[i] = {DEFAULT_IO_FACTOR, DEFAULT_IO_OFFSET};
    }
    saveOutputCalibration(VOLTAGE_OUTPUT, _vo_calibration);
    saveOutputCalibration(CURRENT_OUTPUT, _io_calibration);
}

void ES32D26PLC::writeAnalogOutput(const AnalogOutputType &type, const OutputCalibration *calibration, uint8_t channel, double value)
{
    if (!isValidOutputChannel(channel) || isnan(value))
        return;

    value = constrain(value, 0.0, type.max_value);

    const OutputCalibration &cal = calibration[channel - 1];
    long level = lround((value - cal.offset) / cal.factor);
    dacWrite(analogOutputPins[channel - 1], constrain(level, 0L, 255L));
}

double ES32D26PLC::promptMeasuredOutput(const AnalogOutputType &type, uint8_t channel, uint8_t level)
{
    dacWrite(analogOutputPins[channel - 1], level);
    discardSerialInput(); // Old input must not count as an answer

    Serial.printf("Measure %s%u with a multimeter, it should be around %.1f %s.\n",
                  type.name, channel, level * type.default_factor + type.default_offset, type.unit);
    Serial.printf("Type the value in %s and press Enter...\n", type.unit);

    double measured = readSerialNumber();
    Serial.printf("You typed: %.3f %s\n", measured, type.unit);
    return measured;
}

void ES32D26PLC::calibrateOutput(const AnalogOutputType &type, OutputCalibration *calibration, uint8_t channel)
{
    if (!isValidOutputChannel(channel))
        return;

    double low = promptMeasuredOutput(type, channel, CALIBRATION_LEVEL_LOW);
    double high = promptMeasuredOutput(type, channel, CALIBRATION_LEVEL_HIGH);
    dacWrite(analogOutputPins[channel - 1], 0); // Don't leave the output on

    // Line through both points
    double factor = (high - low) / (CALIBRATION_LEVEL_HIGH - CALIBRATION_LEVEL_LOW);
    double offset = low - CALIBRATION_LEVEL_LOW * factor;

    if (!isValidOutputCalibration(type, factor, offset))
    {
        Serial.println("Calibration failed, nothing changed. Check the values, the wiring and the SW1 switch.");
        return;
    }

    calibration[channel - 1] = {factor, offset};
    saveOutputCalibration(type, calibration);
    Serial.println("Calibration saved.");
}

void ES32D26PLC::loadOutputCalibration(const AnalogOutputType &type, OutputCalibration *calibration)
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", true);

    for (int i = 1; i <= 2; i++)
    {
        double factor = preferences.getDouble((String(type.factor_key) + i).c_str(), type.default_factor);
        double offset = preferences.getDouble((String(type.offset_key) + i).c_str(), type.default_offset);

        // Ignore bad stored values. The two belong together, so both go back to default.
        if (isValidOutputCalibration(type, factor, offset))
            calibration[i - 1] = {factor, offset};
        else
            calibration[i - 1] = {type.default_factor, type.default_offset};
    }

    preferences.end();
}

void ES32D26PLC::saveOutputCalibration(const AnalogOutputType &type, const OutputCalibration *calibration)
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", false);

    for (int i = 1; i <= 2; i++)
    {
        preferences.putDouble((String(type.factor_key) + i).c_str(), calibration[i - 1].factor);
        preferences.putDouble((String(type.offset_key) + i).c_str(), calibration[i - 1].offset);
    }

    preferences.end();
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

double ES32D26PLC::rawVoltageRead(uint8_t channel) const
{
    if (channel < 1 || channel > 4)
        return NAN;

    // Channels 1 and 3 are on ADC2, which can't be read while Wi-Fi is running.
    // A failed read would otherwise look like a real voltage.
    const bool uses_adc2 = (channel == 1 || channel == 3);
    if (uses_adc2 && isWifiStarted())
        return NAN;

    double rawValue = analogReadMilliVolts(voltageInputChannels[channel - 1]);
    return rawValue/1000.0;
}

double ES32D26PLC::readVoltage(uint8_t channel) const
{
    if (channel < 1 || channel > 4)
        return NAN;

    return rawVoltageRead(channel) * _voltage_input_factors[channel - 1] + _voltage_input_offsets[channel - 1];
}

double ES32D26PLC::promptRawVoltage(double ref_voltage, uint8_t channel) const
{
    discardSerialInput(); // Old input must not count as pressing Enter

    Serial.printf("Prepare channel %u with reference voltage: %.2f V\n", channel, ref_voltage);
    Serial.println("Press Enter when ready...");

    // Wait for Enter or any key
    while (!Serial.available())
        delay(10);
    discardSerialInput();

    // Average readings to get a stable voltage
    double sum = 0;
    for (int i = 0; i < 50; i++)
        sum += rawVoltageRead(channel);

    return sum / 50;
}

void ES32D26PLC::CalibrateVoltageInputFactor(double ref_voltage, uint8_t channel)
{
    if (channel < 1 || channel > 4)
        return;

    double raw = promptRawVoltage(ref_voltage, channel);
    double factor = ref_voltage / raw;

    // Written so that a NAN reading is rejected too
    if (!(raw >= MIN_CALIBRATION_RAW_VOLTAGE) || !isValidVoltageFactor(factor))
    {
        Serial.printf("Calibration failed, nothing changed. Raw voltage: %.2f V, calculated factor: %.2f\n", raw, factor);
        Serial.println("Check the wiring and the reference voltage (2 V or more). Channels 1 and 3 need Wi-Fi off.");
        return;
    }

    _voltage_input_factors[channel - 1] = factor;
    _voltage_input_offsets[channel - 1] = 0.0; // One point can't tell the offset
    SaveInputFactors();

    Serial.printf("Raw voltage: %.2f V, Calibration factor: %.2f, New voltage: %.2f V\n", raw, factor, raw * factor);
    Serial.println("Factor saved.");
}

void ES32D26PLC::CalibrateVoltageInputTwoPoint(double ref_low, double ref_high, uint8_t channel)
{
    if (channel < 1 || channel > 4)
        return;

    double raw_low = promptRawVoltage(ref_low, channel);
    double raw_high = promptRawVoltage(ref_high, channel);

    // Line through both points: voltage = raw * factor + offset
    double factor = (ref_high - ref_low) / (raw_high - raw_low);
    double offset = ref_low - raw_low * factor;

    // Written so that NAN readings are rejected too
    if (!(raw_low >= MIN_CALIBRATION_RAW_VOLTAGE) || !(raw_high - raw_low >= MIN_CALIBRATION_RAW_SPAN) ||
        !isValidVoltageFactor(factor) || !isValidVoltageOffset(offset))
    {
        Serial.printf("Calibration failed, nothing changed. Raw voltages: %.3f V and %.3f V, calculated factor: %.3f, offset: %.3f V\n",
                      raw_low, raw_high, factor, offset);
        Serial.println("Check the wiring and the reference voltages: the low one first, 2 V or more, and at least 1.5 V apart. Channels 1 and 3 need Wi-Fi off.");
        return;
    }

    _voltage_input_factors[channel - 1] = factor;
    _voltage_input_offsets[channel - 1] = offset;
    SaveInputFactors();

    Serial.printf("Raw voltages: %.3f V and %.3f V, Calibration factor: %.3f, offset: %.3f V\n", raw_low, raw_high, factor, offset);
    Serial.println("Calibration saved.");
}

void ES32D26PLC::ClearFactors()
{
    for (int i = 0; i < 4; i++)
    {
        _voltage_input_factors[i] = 5.0;
        _voltage_input_offsets[i] = 0.0;
    }
    SaveInputFactors();
}

void ES32D26PLC::LoadInputFactors()
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", true);

    for (int i = 1; i <= 4; i++)
    {
        double factor = preferences.getDouble((String("vi_factors_") + i).c_str(), 5.0);
        double offset = preferences.getDouble((String("vi_offsets_") + i).c_str(), 0.0); // Not stored by older versions

        // Ignore bad stored values. The two belong together, so both go back to default.
        bool valid = isValidVoltageFactor(factor) && isValidVoltageOffset(offset);
        _voltage_input_factors[i-1] = valid ? factor : 5.0;
        _voltage_input_offsets[i-1] = valid ? offset : 0.0;
    }
    
    preferences.end();
}

void ES32D26PLC::SaveInputFactors()
{
    Preferences preferences;
    preferences.begin("ES32D26PLC", false);

    for (int i = 1; i <= 4; i++)
    {
        preferences.putDouble((String("vi_factors_") + i).c_str(), _voltage_input_factors[i-1]);
        preferences.putDouble((String("vi_offsets_") + i).c_str(), _voltage_input_offsets[i-1]);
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