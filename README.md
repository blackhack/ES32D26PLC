# ES32D26PLC

An easy-to-use Arduino library for controlling the **ES32D26 PLC board**. This library simplifies communication with the onboard shift registers, allowing you to manage relays and inputs using familiar syntax.

## Features
* **Relay Control:** Manage 8 outputs via the 74HC595 shift register.
* **Digital Inputs:** Read 8 inputs via the 74HC165 shift register.
* **Voltage Inputs:** Read 4 voltage inputs (0-10 V), with calibration saved to flash.
* **Current Inputs:** Read 4 current inputs (0/4-20 mA), with calibration saved to flash.
* **Logic Inversion:** Easily switch between Active-High and Active-Low input logic.

---

## Installation

The library works on the original **ESP32** only, because the board takes a 38-pin ESP32 module. It doesn't compile for the S2, S3, C3 and other models.

### Arduino IDE
1. Install the **esp32** boards by Espressif from the Boards Manager.
2. Open the Library Manager, search for **ES32D26PLC** and install it.
3. Select the **ESP32 Dev Module** board.
4. Open an example from **File > Examples > ES32D26PLC**.

### PlatformIO
Add the library to your `platformio.ini`:

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
lib_deps = https://github.com/blackhack/ES32D26PLC.git
```

### ESP-IDF (Arduino as a component)
1. Copy the [EspIdfComponent](examples/EspIdfComponent) example to a new folder. It already has the configuration that Arduino needs.
2. In `main/idf_component.yml`, replace the `path` line with the address of the library. ESP-IDF downloads it automatically, and Arduino too:

```yaml
dependencies:
  ES32D26PLC:
    git: https://github.com/blackhack/ES32D26PLC.git
```

3. Write your code in `main/main.cpp`, with `setup()` and `loop()` like in Arduino.
4. Run `idf.py set-target esp32`, and then `idf.py build`.

> **Windows:** Use a short folder, like `C:\projects\plc`. In a long one the build fails with "No such file or directory" or "command line too long", because of the limits that Windows has.

### Supported versions

| Setup | Versions |
| :--- | :--- |
| Arduino IDE | esp32 boards 2.0.17, 3.x and 4.x |
| PlatformIO | `espressif32` 6.x, and [pioarduino](https://github.com/pioarduino/platform-espressif32) for the newer Arduino versions |
| ESP-IDF | 5.5 and 6.1, with Arduino 3.x or 4.x |

---

## API Reference

### Initialization
#### `void begin(bool invert_input_logic = false)`
Initializes the pins used by the shift registers. 
* **invert_input_logic**: If set to `true`, inputs will return `HIGH` when a circuit is closed (pushed) and `LOW` when open. Default is `false`.

---

### Relay Outputs (Channels 1–8)

#### `void digitalWrite(uint8_t channel, uint8_t value)`
Sets a specific relay to `HIGH` (ON) or `LOW` (OFF).

#### `void byteWrite(uint8_t value)`
Sets all 8 relays simultaneously using a single byte (e.g., `0b10101010`).

#### `void clearAll()`
Immediately turns off all 8 relay channels. Equivalent to `byteWrite(0x00)`.

#### `uint8_t digitalReadRelay(uint8_t channel)`
Returns the current software-state of the specified relay.

#### `uint8_t byteReadRelay()`
Returns a single byte representing the state of all 8 relays.

---

### Digital Inputs (Channels 1–8)

#### `uint8_t digitalRead(uint8_t channel)`
Returns the state of a specific input channel.
* **Default Logic:** `HIGH` = Open circuit, `LOW` = Closed circuit.

#### `uint8_t byteRead()`
Returns a byte representing the state of all 8 input channels.

---

### Voltage Inputs (Channels 1–4)

#### `double readVoltage(uint8_t channel)`
Returns the voltage at the input, or `NAN` if it can't be read. Check the result with `isnan()`.

> **Wi-Fi:** Channels 1 and 3 are on the ESP32's ADC2, which can't be used while Wi-Fi is running, so they return `NAN`. Use channels 2 and 4 in Wi-Fi projects.

#### `void CalibrateVoltageInputTwoPoint(double ref_low, double ref_high, uint8_t channel)`
Calibrates a channel against two known voltages and saves the result to flash. This is the recommended method, because it corrects both the scale and the offset. It prompts on `Serial` for each voltage and waits for Enter.
* **ref_low**: 2 V or more.
* **ref_high**: At least 1.5 V above `ref_low`. The closer it is to the highest voltage you need to measure, the better.

Measure both references with a multimeter and pass the real values. See the `CalibrateViTwoPoint` example.

#### `void CalibrateVoltageInputFactor(double ref_voltage, uint8_t channel)`
Same, but with a single reference voltage of 2 V or more. It only corrects the scale, so the error grows as you move away from the reference voltage.

Both methods keep the previous calibration if the result is not believable.

#### `void ClearFactors()`
Resets all channels to the default calibration (factor 5.0, offset 0).

---

### Current Inputs (Channels 1–4)

These inputs work with Wi-Fi on.

> **Never connect a voltage source directly to a current input.** The input is only a small resistor (about 91 Ω) to ground, so even 5 V would push about 55 mA through it and put too much voltage on the ESP32 pin. Always have something in series that limits the current to 20 mA.

#### `double readCurrent(uint8_t channel)`
Returns the current in mA, or `NAN` if the channel is invalid. The ESP32 can't measure very low voltages, so currents below about 1.5 mA are not reliable, and a disconnected input doesn't read 0.

#### `double readCurrentLoop(uint8_t channel, double value_at_4mA, double value_at_20mA)`
Reads a 4-20 mA sensor directly in its own units. Returns `NAN` if the wire is broken or the sensor reports a fault (below 3.6 mA or above 21 mA).

```cpp
double pressure = ES32D26.readCurrentLoop(1, 0, 10); // 0-10 bar sensor on channel 1
if (isnan(pressure))
  Serial.println("Sensor disconnected or faulty");
```

#### `double rawCurrentRead(uint8_t channel)`
Returns the voltage at the ESP32 pin, without calibration. With the 91 Ω resistor, 20 mA gives about 1.82 V.

#### `void CalibrateCurrentInputTwoPoint(double ref_low_mA, double ref_high_mA, uint8_t channel)`
#### `void CalibrateCurrentInputFactor(double ref_mA, uint8_t channel)`
Same as the voltage ones, but with known currents. Use 4 mA or more, and at least 4 mA between the two points. The `CalibrateIiTwoPoint` example explains how to do it with two resistors and a multimeter, without a current source.

#### `void ClearCurrentFactors()`
Resets all channels to the default calibration, which is based on the 91 Ω resistor.

---

### Utility Functions

#### `uint8_t reverseByte(uint8_t b)`
Inverts the bit order of a byte. Useful if you need to mirror the physical mapping of the channels.

#### `String byteToStr(uint8_t value)`
Returns a string representation of a byte including leading zeros. This is helpful for debugging via `Serial.print()`.

| Method | Example Output for `0b00001111` |
| :--- | :--- |
| `Serial.print(0b00001111, BIN)` | `"1111"` |
| `Serial.print(ES32D26.byteToStr(0b00001111))` | `"00001111"` |

---

## Examples

| Example | What it shows |
| :--- | :--- |
| `RelayDigitalWrite` | Turn relays on and off one by one |
| `RelayByteWrite` | Set all the relays at once |
| `RelayRead` | Check which relays are on |
| `InputRead` | Read the digital inputs |
| `VoltageRead` | Read a voltage input |
| `CalibrateViFactors` | Calibrate a voltage input with one known voltage (simple) |
| `CalibrateViTwoPoint` | Calibrate a voltage input with two known voltages (best) |
| `ClearViCalibration` | Delete the voltage calibration |
| `CurrentRead` | Read a current input |
| `CurrentLoopSensor` | Read a 4-20 mA sensor in its own units |
| `CalibrateIiFactors` | Calibrate a current input with one known current (simple) |
| `CalibrateIiTwoPoint` | Calibrate a current input with two known currents (best) |
| `ClearIiCalibration` | Delete the current calibration |
| `EspIdfComponent` | Complete project for ESP-IDF |

---

## Basic Example

```cpp
#include "ES32D26PLC.h"

void setup() 
{
  ES32D26.begin();

  // Turn each relay on one by one
  for (int i = 1; i <= 8; ++i)
  {
    ES32D26.digitalWrite(i, HIGH);
    delay(500);
  }

  // Turn each relay off one by one
  for (int i = 8; i >= 1; --i)
  {
    ES32D26.digitalWrite(i, LOW);
    delay(500);
  }
}

void loop() 
{
}
```
