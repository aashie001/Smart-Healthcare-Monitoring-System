# Test Cases

All tests were performed in Wokwi, using the dashboard on the phone, and public MQTT broker.

| ID | Scenario | Steps | Expected Result | Result |
| --- | --- | --- | --- | --- |
| T1 | Queue | Run sensor tasks | Value display on the screen and on OLED | Pass |
| T2 | Queue Full | Send values to screen task too quickly | Dropped values reported | Pass |
| T3 | Watchdog | Make vitals task hang | ESP32 restarts on timeout | Pass |
| T4 | Topic subscription based on role | Subscribe on the phone | Medical, facility, alert topics receive relevant data | Pass |
| T5 | Summary | Allow time for the summary interval to pass | Display Average, Minimum, and Maximum | Pass |
| T6 | Level configuration | Set slider to 40, 70, 95 and click confirm | Display Normal, Warning (capped at 80), then Critical (buzzer & LED) | Pass |
| T7 | Bed Preset | Click Sleep, Breathing, Emergency | Servos position at 10, 45, 90 | Pass |
| T8 | Bed Auto Mode | Turn auto mode on | Angle of bed adjusts to simulated heart rate and SpO2 | Pass |
| T9 | Manual Sampling | Set sampling to 20 s then 60 s | Reading frequency decreases | Pass |
| T10 | Auto Sampling | Turn on automatic sampling | Sampling frequency changes between 5 s and 30 s | Pass |
| T11 | WiFi Outage | Turn on then off simulated WiFi outage | Readings go OFFLINE and are stored locally then synchronized | Pass |
| T12 | MQTT Outage | Turn on then off simulated MQTT outage | Readings go OFFLINE (mqtt), beep, then synchronized | Pass |
