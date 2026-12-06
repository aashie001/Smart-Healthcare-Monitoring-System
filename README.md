# Smart Healthcare Monitoring System

This is my internship project for Elevance Skills (Embedded Systems). It is an ESP32 patient monitoring system that I built and tested in the Wokwi simulator. I did not use a real ESP32, and all the patient and room readings are simulated.

Wokwi project: https://wokwi.com/projects/480943212103624705

## What I built
The ESP32 runs several FreeRTOS tasks at the same time. They create fake patient and room readings, show them on an OLED screen, send them over MQTT, and take commands from a dashboard on my phone.

Task 1 - Several sensors with FreeRTOS
- Separate tasks for vitals, blood pressure, the room, MQTT, alerts and the display
- A queue passes readings between tasks, a semaphore wakes the alert task, and a mutex protects the shared values
- A 20 second watchdog restarts the ESP32 if a task hangs
- I used blood pressure as the extra health reading. There is no ECG.

Task 2 - Two dashboards
- Medical: heart rate, SpO2, body temperature and blood pressure
- Facility: room temperature, oxygen and air quality (AQI)
- Each one has its own MQTT topic, and gauges show safe ranges
- Warnings go to a separate alerts topic, and every minute it sends an average, minimum and maximum

Task 3 - Medication dose
- A slider sets the dose from 0 to 100 mg/hr and the OLED shows it
- The dose can only go up by a small step each second
- Above 80 it waits for a Confirm button, then the red LED blinks and the buzzer sounds
- This is only a classroom simulation. It is not a medical device.

Task 4 - Bed angle
- A servo moves the bed from 0 to 90 degrees in small steps so it never jumps
- Presets are Sleep (10), Breathing (45) and Emergency (90)
- In auto mode the bed follows the simulated SpO2 and heart rate

Task 5 - Sampling rate
- A slider sets how often the sensors read, from 5 to 60 seconds
- In auto mode it reads every 5 seconds when vitals look abnormal and every 30 seconds when they look normal
- The commands go through a queue

Task 6 - Offline detection
- The ESP32 checks Wi-Fi, the MQTT broker and free memory, and reports ONLINE, DEGRADED or OFFLINE
- When it is offline, the OLED shows LOGGING OFFLINE and the buzzer beeps differently for a Wi-Fi problem and an MQTT problem
- While offline it saves up to 60 readings, and when the connection is back it sends them
- It retries after 5, 10, 20, 40 and then 60 seconds

## Parts and pins (all simulated)
ESP32 DevKit C V4, SSD1306 OLED, servo, buzzer, two red LEDs with 220 ohm resistors, two push buttons.
- Vitals alert LED: GPIO 2
- Dose alarm LED: GPIO 4
- Buzzer: GPIO 5
- Servo: GPIO 18
- OLED: SDA 21, SCL 22
- Wi-Fi failure button: GPIO 25
- MQTT failure button: GPIO 26

## MQTT topics
I used the public HiveMQ broker. Every topic starts with aashi001/hms/

The ESP32 publishes: medical, facility, alerts, summary/medical, summary/facility, dosage/status, bed/status, rate/status, system/status, backlog

The ESP32 listens to: dosage/set, dosage/confirm, bed/set, bed/mode, bed/auto, rate/set, rate/auto

The broker is public with no login, so I only send simulated data. There are no passwords or keys in this project.

## How to run it
1. Open the Wokwi link above and press Play. Or make a new ESP32 project and copy in Wokwi/diagram.json, Wokwi/libraries.txt and SRC/sketch.ino.
2. Libraries: Adafruit SSD1306, Adafruit GFX, PubSubClient and ESP32Servo.
3. For the dashboard I used the IoT MQTT Panel app on my phone, connected to a public HiveMQ broker, with gauges, text boxes, sliders, switches and buttons for the topics above.
4. To test offline mode, click the red button (Wi-Fi) or the green button (MQTT) in the simulation, or type w or m in the Serial Monitor and press Enter.

## Problems I ran into
- The ESP32 DevKit V1 was not in my Wokwi parts list, so I used the DevKit C V4. The pin labels are different, and my first LED did not blink until I used the right GPIO 2.
- The Wi-Fi in Wokwi sometimes takes a long time to connect, and sometimes it stalls.
- The HiveMQ web client kept timing out on my network, so I used the phone app instead.

## Screenshots
There are more in the Screenshots folder.

![Task 1 OLED](Screenshots/Task01_step5_oled.jpeg)
![Task 1 MQTT published](Screenshots/Task01_step8_published.jpeg)
![Medical dashboard](Screenshots/Task_02_Medical_Dashboard1.jpeg)
![Facility and alert dashboard](Screenshots/Task_02_Facility%20and%20Alert%20Dashboard.jpeg)
![Summary output](Screenshots/Task_02_Summary_Output.jpeg)
![Dose warning](Screenshots/Task_03_Warning_OLED.jpeg)
![Dose critical](Screenshots/Task_03_Critical_Alert.jpeg)
![Bed at 45](Screenshots/Task_04_Bed_45_Breathing.jpeg)
![Bed at 90](Screenshots/Task_04_Bed_90_Emergency.jpeg)
![Sampling 20 s](Screenshots/Task_05_Manual_20s.jpeg)
![Logging offline](Screenshots/Task_06_Logging_Offline.jpeg)
![MQTT failure](Screenshots/Task_06_MQTT_Failure.jpeg)
![Backlog in the app](Screenshots/Task_06_Backlog_App.jpeg)

## Folders
- SRC: the final code
- Wokwi: diagram.json and libraries.txt
- Screenshots: pictures of the simulation and the phone dashboard

## Limits
- All readings are random numbers, not real measurements
- The dose feature is for learning only
- The saved readings are kept in RAM, so a restart deletes them. They hold about 5 minutes of data.
- The Wi-Fi and MQTT failures in my demo are created with buttons
- The MQTT broker is public and has no authentication

## What I would do next
Save the readings in flash memory so they survive a restart, add a real pulse or ECG sensor, add TLS and login for MQTT, and use a hosted dashboard.

Aashi Manker, B.Tech ECE, Medi-Caps University
