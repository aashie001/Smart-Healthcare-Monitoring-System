# Smart Healthcare Monitoring System

As part of my internship at Elevance Skills (Embedded Systems), I developed and simulated an ESP32 patient monitoring system using the Wokwi simulator. There are no actual patients or rooms being monitored.

Wokwi project: https://wokwi.com/projects/480943212103624705

## What I built
The ESP32 runs several FreeRTOS tasks to generate fake patient and room parameters to display on an OLED display. These readings are then transmitted over MQTT to a mobile dashboard.

Task 1 - Multiple FreeRTOS tasks
- Separate tasks run vitals, blood pressure, the room, MQTT, alarms, and display.
- Data are transferred via a queue, an alert is activated by a semaphore, and critical areas are guarded by a mutex.
- To detect frozen tasks, a 20 second watchdog is implemented on the ESP32.
- No actual ECG sensor is used; blood pressure was measured to simulate vital sign monitoring.

Task 2 - Multiple Dashboards
- Medical Dashboard displaying vital signs.
- Facility Dashboard showing environmental variables of the room.
- Appropriate MQTT topics correspond to each dashboard with alarm gauges.
- Warnings are sent on a separate MQTT topic and the average, minimum and maximum of the last minute readings are periodically sent.

Task 3 - Dose of Medication

- OLED displays medicine dose between 0 to 100 mg/hr.
- Dose can be set from the dashboard slider. Increases are rate-limited to 10 mg/hr per second; decreases apply immediately.
- Safety levels: Normal (up to 60), Warning (above 60), Critical (above 80).
- If the requested dose is above 80, the red LED blinks fast and the buzzer sounds right away, and the OLED shows CONFIRM NEEDED. The dose is held at 80 until the doctor confirms.
- After confirmation the dose rises to the requested value and the alarm continues until the dose is lowered to 80 or below.
- This is a demonstration of how a patient care unit operates; please do not build this circuit.

Task 4 - Bed Angle
- The servo can slowly move the bed angle from 0 to 90 degrees.
- Default angles are 10, 45, and 90 degrees for sleep, breathing, and emergency, respectively.
- In auto mode, the angle of the bed varies according to the simulated values of SpO2 and heart rate.

Task 5 - Sampling rate
- Sensor sampling interval can be adjusted between 5 to 60 seconds with a slider.
- In automatic mode, vital signs are read every 5 seconds if they are abnormal, and every 30 seconds if normal.
- Sampling rate commands are stored in a queue.

Task 6 - Offline status check
- The ESP32 is able to determine its current status based on checking the connection to the Wi-Fi network and MQTT broker as well as free RAM. Statuses are ONLINE, DEGRADED, and OFFLINE.
- During OFFLINE status the OLED displays LOGGING OFFLINE and a different buzzer sound for Wi-Fi and MQTT failures.
- Offline readings, up to 60, are transmitted when the ESP32 is back online.
- Readings are retransmitted with delays of 5, 10, 20, 40 and 60 seconds.

## Components and connection diagram (Simulated)
ESP32 DevKit C V4, SSD1306 OLED, servo motor, buzzer, two red LEDs with 220 ohm resistors and two push buttons.
- LED (Vitals Alert): GPIO 2
- LED (Dosage Alarm): GPIO 4
- Buzzer: GPIO 5
- Servo: GPIO 18
- OLED: SDA 21, SCL 22
- Button (Wi-Fi fail): GPIO 25
- Button (MQTT fail): GPIO 26

## MQTT Topics
I utilized HiveMQ's public broker. Topics start with aashi001/hms/

The ESP32 publishes: medical, facility, alerts, summary/medical, summary/facility, dosage/status, bed/status, rate/status, system/status, backlog

The ESP32 listens to: dosage/set, dosage/confirm, bed/set, bed/mode, bed/auto, rate/set, rate/auto

For safety, I've restricted the message payload to simulation data as the public broker allows public access. No authentication is used in this project.

## Instructions to Run
1. Navigate to the Wokwi project using the link above and click 'Play'. Or download Wokwi/diagram.json, Wokwi/libraries.txt and SRC/sketch.ino and add to an ESP32 project.
2. Ensure you have the following libraries installed: Adafruit SSD1306, Adafruit GFX, PubSubClient and ESP32Servo.
3. On my phone, I used the app 'IoT MQTT Panel' to create widgets to display MQTT data sent through HiveMQ's public broker.
4. To test offline mode, click the red button (Wi-Fi failure) or the green button (MQTT failure) in the Wokwi simulation. Click the same button again to switch the failure off.

## Difficulties Encountered
- The DevKit V1 is not available in Wokwi, so I had to use the DevKit C V4. This is slightly different and requires some adjustments. For example, my LED wouldn't blink at first.
- Sometimes connection to the Wi-Fi in the Wokwi simulation takes very long and is very buggy.
- The HiveMQ web based MQTT client repeatedly timed out on my network, so I used the IoT MQTT Panel phone app instead.

## Screen Captures
Additional pictures can be found in the Screenshots folder.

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

## Directory Structure

- SRC: the final sketch
- Wokwi: diagram.json and libraries.txt
- Screenshots: pictures of the simulation and the phone dashboard
- Documentation: test scenarios
- Smart Health care Monitoring Report.pdf: the project report
- systemArchitecture.jpg and workflow.png: the two diagrams
- BUG_LOG.md, ASSUMPTIONS.md, SELF_ATTESTATION.md: the extra required files

## Constraints
- All values read are random.
- Dosage logic is merely a proof of concept.
- Readings stored in RAM last for about 5 minutes until next power cycle.
- Wi-Fi and MQTT failures in this project are simulated via buttons.
- A public MQTT broker is used without any form of authentication.

## Enhancements to implement next
Use internal flash to store data, add a pulse/ECG sensor, secure MQTT transmission with TLS, and host the MQTT dashboard on a private web server.

Aashi Manker, B.Tech ECE, Medi-Caps University
