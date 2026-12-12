#include "ES32D26PLC.h"

// Reads the current on input Ii1 every second.
// WARNING: never connect a voltage directly to a current input, it can damage the ESP32.

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();
}

void loop()
{
  double current = ES32D26.readCurrent(1); // Channel 1 to 4

  Serial.print("Ii1: ");
  Serial.print(current);
  Serial.println(" mA"); // With nothing connected it shows about 1.5 mA, that's normal

  delay(1000);
}
