#include "ES32D26PLC.h"

// Reads a 4-20 mA sensor on input Ii1, directly in the units of the sensor.
// This example uses a pressure sensor of 0 to 10 bar. Change the values for yours.
const double VALUE_AT_4MA = 0;
const double VALUE_AT_20MA = 10;

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();
}

void loop()
{
  double pressure = ES32D26.readCurrentLoop(1, VALUE_AT_4MA, VALUE_AT_20MA);

  if (isnan(pressure))
  {
    Serial.println("Sensor disconnected or faulty");
  }
  else
  {
    Serial.print("Pressure: ");
    Serial.print(pressure);
    Serial.println(" bar");
  }

  delay(1000);
}
