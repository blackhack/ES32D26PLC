#include "ES32D26PLC.h"

// Calibrates the voltage output Vo1. You only need a multimeter.
// The calibration is saved, so you only need to do it once. Then upload VoltageWrite.
//
// 1. Set the SW1 switch of the board to voltage output (Vo1).
// 2. Disconnect everything from Vo1, the voltage changes during the calibration.
// 3. Set the multimeter to DC volts and connect it between Vo1 and GND.

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 4. Open the Serial Monitor. It asks two times for the voltage you see in the multimeter.
  ES32D26.CalibrateVoltageOutput(1); // Channel

  // 5. Check it: the multimeter should show about 5V now.
  ES32D26.writeVoltage(1, 5.0);
}

void loop()
{
}
