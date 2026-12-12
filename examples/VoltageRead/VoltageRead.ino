#include "ES32D26PLC.h"

// Reads the voltage on input Vi1 every second.

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();
}

void loop()
{
  double voltage = ES32D26.readVoltage(1); // Channel 1 to 4

  Serial.print("Vi1: ");
  Serial.print(voltage);
  Serial.println(" V"); // Channels 1 and 3 show "nan" if Wi-Fi is on

  delay(1000);
}
