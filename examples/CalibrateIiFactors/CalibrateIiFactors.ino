#include "ES32D26PLC.h"

// Simple calibration of input Ii1, with one known current.
// The calibration is saved, so you only need to do it once. Then upload CurrentRead.
//
// You don't need a current source, only a 220 ohm resistor and a multimeter.
// WARNING: never connect 5V directly to Ii1, always through the resistor.
//
// 1. Measure the resistor with the multimeter, before connecting it.
// 2. Connect it between the 5V output of the board and Ii1:   5V ---[ 220 ohm ]--- Ii1
// 3. Measure the voltage between the two ends of the resistor.
// 4. Write both values here.
const double RESISTOR_OHMS = 220.0;
const double RESISTOR_VOLTS = 3.54;

const double REFERENCE = RESISTOR_VOLTS / RESISTOR_OHMS * 1000; // In mA, about 16

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  // 5. Open the Serial Monitor and press Enter (any key works) when it asks.
  ES32D26.CalibrateCurrentInputFactor(REFERENCE, 1); // Current in mA, channel
}

void loop()
{
  Serial.print("Ii1: ");
  Serial.print(ES32D26.readCurrent(1));
  Serial.println(" mA");

  delay(1000);
}
