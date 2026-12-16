# Bug Log

Problems during construction and test with solutions.

| # | Problem | Cause | Solution |
|---|---|---|---|
| 1 | LED doesn’t blink. | Pin D2 on DevKit C V4 is not GPIO 2. | Connected the LED to GPIO 2 instead. |
| 2 | DevKit V1 not on list in Wokwi. | Not in my list of parts. | Used DevKit C V4. |
| 3 | HiveMQ web client says “Connect timed out.” | Connection using WebSockets blocked by my network. | Used mobile phone app. |
| 4 | First broker refused phone app connection. | Rejected by my network. | Connected to a different public broker. |
| 5 | Only units shown on gauge in Dashboard. | Missing 001 in topic name. | Corrected the topic name. |
| 6 | Empty gauges for room temperature and AQI. | Misconfigured settings although data received. | Re-created gauges copying a working one. |
| 7 | Compilation error near SSD1306_SWITCHCAPV | File copy command probably failed and only partially copied the code. | Re-copied and pasted the file. |
| 8 | Wi-Fi simulation on Wokwi would occasionally fail to connect. | Simulation Wi-Fi would be very slow or stop. | Code is written to handle this and display OFFLINE or DEGRADED status when it retries to connect. |
| 9 | Failure buttons were ‘ON’ by default. | Connective wiring pulled buttons’ internal contacts to GND. | Connected other pin of the buttons to GND. |
| 10 | Decimal value was outputted by the bed angle slider. | Slider step set to 0.9. | Changed the slider step to 1. |
| 11 | Reading was removed from buffer. | System was offline for more than 5 minutes. | As documented in limitations. |
| 12 | Dose alarm (red LED and buzzer) did not start when a dose above 80 mg/hr was requested. | The dose was held at 80 until Confirm was pressed, and the critical level was based only on the current dose, so it never went above 80 while waiting. | Changed the check in doseTask to `currentDose > DOSE_CRITICAL \|\| waitingConfirm`, so the alarm starts as soon as a dose above 80 is requested. Tested in Wokwi. |
| 13 | README described the dose alarm as starting at exactly 80 mg/hr. | The wording did not match the code, where Critical is above 80 and the dose is held at 80 until confirmed. | Rewrote the Task 3 section of the README to match the actual behaviour. |
| 14 | Watchdog behaviour could not be shown during normal runs. | The vitals task never hangs on its own. | Added the SIMULATE_HANG switch, set it to 1 to force a hang, confirmed the ESP32 reset after about 20 s, then set it back to 0. |
