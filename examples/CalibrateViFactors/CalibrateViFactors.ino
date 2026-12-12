#include "ES32D26PLC.h"

// Simple calibration of input Vi1, with one known voltage.
// The calibration is saved, so you only need to do it once. Then upload VoltageRead.
//
// 1. Connect a known voltage to Vi1, for example the 3.3V output of the board.
// 2. Measure it with a multimeter and write the value here.
const double REFERENCE = 3.30;

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 3. Open the Serial Monitor and press Enter (any key works) when it asks.
  ES32D26.CalibrateVoltageInputFactor(REFERENCE, 1); // Voltage, channel
}

void loop()
{
  Serial.print("Vi1: ");
  Serial.print(ES32D26.readVoltage(1));
  Serial.println(" V");

  delay(1000);
}
