#include "ES32D26PLC.h"

// Calibrates the current output Io1. You only need a multimeter.
// The calibration is saved, so you only need to do it once. Then upload CurrentWrite.
//
// 1. Set the SW1 switch of the board to current output (Io1).
// 2. Disconnect everything from Io1, the current changes during the calibration.
// 3. Set the multimeter to DC milliamps (mA) and connect it between Io1 and GND.
//    Put the red probe in the mA socket of the multimeter, and back in the V socket when you finish.

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 4. Open the Serial Monitor. It asks two times for the current you see in the multimeter.
  ES32D26.CalibrateCurrentOutput(1); // Channel

  // 5. Check it: the multimeter should show about 10mA now.
  ES32D26.writeCurrent(1, 10.0);
}

void loop()
{
}
