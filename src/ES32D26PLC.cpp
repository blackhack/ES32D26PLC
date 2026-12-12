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