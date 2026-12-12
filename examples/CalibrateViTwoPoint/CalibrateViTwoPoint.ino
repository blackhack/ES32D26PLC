#include "ES32D26PLC.h"

// Best calibration of input Vi1, with two known voltages.
// The calibration is saved, so you only need to do it once. Then upload VoltageRead.
//
// 1. Measure both voltages with a multimeter and write the values here.
//    The 3.3V and 5V outputs of the board work. If you have up to 10V, use it as the high one.
const double LOW_VOLTAGE = 3.30;
const double HIGH_VOLTAGE = 5.00;

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 2. Open the Serial Monitor. It asks for each voltage: connect it to Vi1 and press Enter.
  ES32D26.CalibrateVoltageInputTwoPoint(LOW_VOLTAGE, HIGH_VOLTAGE, 1); // Low, high, channel
}

void loop()
{
  Serial.print("Vi1: ");
  Serial.print(ES32D26.readVoltage(1));
  Serial.println(" V");

  delay(1000);
}
