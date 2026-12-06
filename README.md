Smart Healthcare Monitoring (ESP32, FreeRTOS, MQTT)

A remote healthcare monitoring system implemented using an ESP32. As part of this project, no actual ESP32 was used and instead all of it was simulated on Wokwi. Real-world data was also simulated.

[https://wokwi.com/projects/480943212103624705]

Functionality
An ESP32 executes multiple FreeRTOS tasks. Simulated patient and environment data is collected, displayed on an OLED, published via MQTT and remote control is received on a phone dashboard.

Task Developed
1. Multisensor with FreeRTOS Tasks. Tasks include medical, blood pressure (no ECG), environment, MQTT, alarm and OLED. Data is controlled using a queue, binary semaphore, mutex and 20s watchdog timer.
2. Role-specific phone dashboards. Medical section contains medical data (heartrate, SpO2, temperature and BP) and Facility section has environmental information (temperature, oxygen, and AQI). Safe data value ranges are indicated by gauges. An alerts section and 1 minute summary (average, minimum and maximum values) exist too.
3. Medication dosing. A phone dashboard has a 0-100mg/hr slider. Normal, warning and critical thresholds are shown. There is a maximum allowable rate of increase. If a dose above 80 is requested then a Confirm button must be pressed. When this occurs a red light and buzzer activate. Again, this is for educational purposes only and not a medical product.
4. Bed height. A servo is used to raise/lower a bed in small increments (range 0-90 degrees). There are 3 pre-set positions – Sleep, Breathing and Emergency. Auto mode changes the bed height according to simulated heartrate and SpO2 values.
5. Sensor sampling. Sampling frequency can be changed between 5-60 seconds using a slider. Auto mode automatically samples every 5 seconds for abnormal medical data and every 30 seconds for normal data. Commands are processed in a queue.
6. Disconnection. ONLINE, DEGRADED and OFFLINE statuses are recognised. When disconnected, the OLED screen displays LOGGING OFFLINE. Different buzzer sequences are used depending on the cause of disconnection. Data is stored in a 60-sample backlog. This is auto-transmitted once reconnection is achieved. Disconnection attempts occur after intervals of 5, 10, 20, 40 and 60 seconds.

Hardware (All hardware simulated)
ESP32 DevKit C V4, OLED (SSD1306), servo, buzzer, 2 x 220ohm resistors and 2 x red LEDs. Push buttons are also included.

Hardware Pin
Vitals alarm LED GPIO 2
Dosage alarm LED GPIO 4
Buzzer GPIO 5
Servo control GPIO 18
OLED SDA GPIO 21
OLED SCL GPIO 22
Wi-Fi disconnection button GPIO 25
MQTT disconnection button GPIO 26

MQTT Topics (Published to and subscribed from a public HiveMQ broker. Topics all begin with ‘aashi001/hms/’)
Topics published by the ESP32: medical, facility, alerts, summary/medical, summary/facility, dosage/status, bed/status, rate/status, system/status, backlog

Topics the ESP32 subscribes to: dosage/set, dosage/confirm, bed/set, bed/mode, bed/auto, rate/set, rate/auto

As the broker is public and does not require authentication, only simulated data is published. No passwords or keys are implemented in this project.
Implementation

1. Access the Wokwi project link above and hit Play. Alternatively, generate a fresh ESP32 project and import the files: Wokwi/diagram.json, Wokwi/libraries.txt and SRC/sketch.ino.
2. Libraries: Adafruit SSD1306, Adafruit GFX, PubSubClient and ESP32Servo.
3. Phone dashboard: IoT MQTT Panel app. A public HiveMQ broker is used for connectivity. Gauges and text are shown on the relevant topics. Controls (sliders, switches and buttons) are also present to input commands.
4. To test disconnection functionality, either press the red (for Wi-Fi) or green (for MQTT) button in the Wokwi simulation or enter ‘w’ or ‘m’ into the Serial Monitor.

Folder layout
SRC/ Final sketch
Wokwi/ diagram.json and libraries.txt
Screenshots/ Screenshots of the Wokwi simulation and phone dashboard.
Project constraints

All aspects are simulated. Random but medically appropriate data is generated for sensors.
Medication dosing is purely for educational use and is not a medical instrument.
The backlog is stored in RAM and so is erased upon restarting. It contains 60 samples (approximately 5 minutes of 5 second data).
Wi-Fi and MQTT disconnections in the demonstration are mimicked by pressing buttons.
Furthermore, the MQTT broker is public and does not need authentication.

Future development
Implement flash (SPIFFS) storage for the backlog to ensure it is retained on restart. Incorporate a genuine ECG or pulse sensor. Include TLS and authentication. Transition dashboards to a cloud service.

Aashi Manker (B.Tech ECE, Medi-Caps University)
