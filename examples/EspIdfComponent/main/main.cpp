#include <Arduino.h>
#include "ES32D26PLC.h"

// The same as in the Arduino IDE, but built with ESP-IDF.
// Turns relay 1 on and off, and shows the voltage on input Vi2.

void setup()
{
  Serial.begin(115200);
  ES32D26.begin();
}

void loop()
{
  ES32D26.digitalWrite(1, HIGH);
  delay(1000);

  ES32D26.digitalWrite(1, LOW);
  delay(1000);

  Serial.print("Vi2: ");
  Serial.print(ES32D26.readVoltage(2));
  Serial.println(" V");
}
