# Assumptions

- Wokwi simulation only. No physical ESP32 was used.
- Values for patients and rooms are randomly generated and realistic. They do not represent any real-life measurements.
- Safe limits (heart rate > 90, SpO2 < 96, temperature > 38.0, room temperature > 28.0, O2 < 19.5, AQI > 100) are for illustration purposes only.
- Dosage is for demonstration purposes only. This is not a medical device.
- Blood pressure is the extra health reading. ECG was not built.
- No login is required as the system uses the public HiveMQ broker.
- Phone dashboard (IoT MQTT Panel) is a mobile app. It’s not provided in the Wokwi link.
- Wi-Fi is Wokwi-GUEST, with no password.
- Errors with the Wi-Fi or MQTT broker connection in Task 6 have been simulated with te two push buttons on the IoT Panel or inputs into the Serial Monitor.
- Up to 60 readings are stored on RAM within the offline buffer, this represents approximately 5 minutes of storage with sampling interval of 5 seconds. If the device is restarted, data within the buffer is lost.
- Sensor tasks share the same sample interval (from 5 to 60 seconds). For stable vitals 30 seconds interval is used, for abnormal vitals 5 seconds interval is used, when Auto mode is enabled.
- When dosage more than 80mg/hr is requested, confirmation is needed. Dose increases at the maximum rate of 10mg/hr per second.
- Measurements stored in the buffer are sent with the time elapsed since the ESP32 was turned on.
