#include "ES32D26PLC.h"

// Deletes the saved calibration of all the current inputs (Ii1 to Ii4).

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  ES32D26.ClearCurrentFactors();
  Serial.println("Current calibration cleared.");
}

void loop()
{
}
