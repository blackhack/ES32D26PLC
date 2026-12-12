#include "ES32D26PLC.h"

// Measure your references with a multimeter and write the real values here.
// The 3.3V and 5V outputs of the board work, but a higher second voltage (up to 10V) is more accurate.
const double REF_LOW = 3.3;
const double REF_HIGH = 5.0;

void setup()
{
  Serial.begin(115200);

  ES32D26.begin(); // Loads the saved calibration
}

void loop()
{
  // Send a channel number (1-4) to calibrate it
  if (Serial.available())
  {
    int channel = Serial.read() - '0';
    if (channel >= 1 && channel <= 4)
      ES32D26.CalibrateVoltageInputTwoPoint(REF_LOW, REF_HIGH, channel);
  }

  Serial.println("### Voltage Readings (send 1-4 to calibrate a channel) ###");
  for (int i = 1; i <= 4; i++)
    Serial.printf("Vi channel %d: %.2f V\n", i, ES32D26.readVoltage(i));

  delay(2000);
}
