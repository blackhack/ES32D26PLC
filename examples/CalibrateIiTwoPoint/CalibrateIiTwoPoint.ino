#include "ES32D26PLC.h"

// Best calibration of input Ii1, with two known currents.
// The calibration is saved, so you only need to do it once. Then upload CurrentRead.
//
// You don't need a current source, only two resistors (1k and 220 ohm) and a multimeter.
// WARNING: never connect 5V directly to Ii1, always through one of the resistors.
//
// 1. Measure both resistors with the multimeter, before connecting them.
// 2. Connect the 1k between the 5V output of the board and Ii1:   5V ---[ 1k ]--- Ii1
// 3. Measure the voltage between the two ends of the resistor.
// 4. Do the same with the 220 ohm, and write all the values here.
const double LOW_OHMS = 1000.0; // The 1k resistor gives the low current
const double LOW_VOLTS = 4.58;

const double HIGH_OHMS = 220.0; // The 220 ohm resistor gives the high current
const double HIGH_VOLTS = 3.54;

const double LOW_CURRENT = LOW_VOLTS / LOW_OHMS * 1000;    // In mA, about 4.6
const double HIGH_CURRENT = HIGH_VOLTS / HIGH_OHMS * 1000; // In mA, about 16

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 5. Open the Serial Monitor. It asks for each current: connect the 1k and press Enter,
  //    then change it for the 220 ohm and press Enter.
  ES32D26.CalibrateCurrentInputTwoPoint(LOW_CURRENT, HIGH_CURRENT, 1); // Low, high, channel
}

void loop()
{
  Serial.print("Ii1: ");
  Serial.print(ES32D26.readCurrent(1));
  Serial.println(" mA");

  delay(1000);
}
