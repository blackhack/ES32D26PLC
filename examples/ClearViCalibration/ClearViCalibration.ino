#include "ES32D26PLC.h"

// Deletes the saved calibration of all the voltage inputs (Vi1 to Vi4).

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  ES32D26.ClearFactors();
  Serial.println("Voltage calibration cleared.");
}

void loop()
{
}
