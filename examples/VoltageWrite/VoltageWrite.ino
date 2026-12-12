#include "ES32D26PLC.h"

// Changes the voltage of output Vo1: 2V, 5V and 8V.
// Set the SW1 switch of the board to voltage output (Vo1) first.

void setup()
{
  ES32D26.begin();
}

void loop()
{
  ES32D26.writeVoltage(1, 2.0); // Channel (1 or 2), volts (0 to 10)
  delay(3000);

  ES32D26.writeVoltage(1, 5.0);
  delay(3000);

  ES32D26.writeVoltage(1, 8.0);
  delay(3000);
}
