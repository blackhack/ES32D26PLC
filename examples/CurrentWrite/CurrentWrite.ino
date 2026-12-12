#include "ES32D26PLC.h"

// Changes the current of output Io1: 4mA, 12mA and 20mA.
// Set the SW1 switch of the board to current output (Io1) first.

void setup()
{
  ES32D26.begin();
}

void loop()
{
  ES32D26.writeCurrent(1, 4.0); // Channel (1 or 2), milliamps (0 to 20)
  delay(3000);

  ES32D26.writeCurrent(1, 12.0);
  delay(3000);

  ES32D26.writeCurrent(1, 20.0);
  delay(3000);
}
