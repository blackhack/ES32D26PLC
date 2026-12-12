#include "ES32D26PLC.h"

// Deletes the saved calibration of all the analog outputs (Vo1, Vo2, Io1 and Io2).

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();

  ES32D26.ClearOutputCalibration();
  Serial.println("Output calibration cleared.");
}

void loop()
{
}
