#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>
#include <freertos/semphr.h>
#include <esp_task_wdt.h>

#define SIMULATE_HANG 0 // 1 = make the vitals task hang on purpose (watchdog test)

// Safe limits used for alerts (demo values, not real medical limits)
#define HR_MAX 90
#define SPO2_MIN 96
#define BODYTEMP_MAX 38.0
#define ROOMTEMP_MAX 28.0
#define O2_MIN 19.5
#define AQI_MAX 100

// How often to send a summary: this many 5-second rounds (12 rounds = 1 minute)
#define SUMMARY_EVERY_LOOPS 12

// ---- Dosage simulation (educational only, not a medical device) ----
#define DOSE_LED_PIN 4 // red LED for the dosage alarm
#define BUZZER_PIN 5
#define DOSE_WARNING 60  // above this: Warning
#define DOSE_CRITICAL 80 // above this: Critical (needs confirmation)
#define DOSE_MAX_RISE 10 // the dose can rise by at most this much per second

// ---- Bed control (simulation) ----
#define BED_SERVO_PIN 18
#define BED_SLEEP 10 // degrees
#define BED_BREATHING 45
#define BED_EMERGENCY 90

// ---- Sampling rate (how often the sensors take a reading) ----
#define SAMPLE_MIN 5   // seconds, lowest the slider can set
#define SAMPLE_MAX 60  // seconds, highest the slider can set
#define SAMPLE_FAST 5  // auto mode: abnormal vitals
#define SAMPLE_SLOW 30 // auto mode: stable vitals

// ---- Fault tolerance (offline detection) ----
#define WIFI_FAULT_PIN 25    // push button: simulate a Wi-Fi failure
#define MQTT_FAULT_PIN 26    // push button: simulate an MQTT broker failure
#define GRACE_MS 10000UL     // a new problem is DEGRADED for this long, then OFFLINE
#define RETRY_START_S 5      // first wait between reconnect attempts (seconds)
#define RETRY_MAX_S 60       // the wait doubles each time, up to this
#define BUFFER_SIZE 60       // readings kept while offline
#define LOW_HEAP_BYTES 20000 // below this much free memory the system is DEGRADED

#define STATE_ONLINE 0
#define STATE_DEGRADED 1
#define STATE_OFFLINE 2

#define FAIL_NONE 0
#define FAIL_WIFI 1
#define FAIL_MQTT 2
#define FAIL_MEMORY 3

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
WiFiClient espClient;
PubSubClient mqtt(espClient);
Servo bedServo;

QueueHandle_t dataQueue;     // sensor tasks put readings here
QueueHandle_t rateQueue;     // dashboard commands for the sampling task
QueueHandle_t offlineQueue;  // readings saved while there is no connection
SemaphoreHandle_t alertSem;  // wakes the alert task
SemaphoreHandle_t dataMutex; // protects the shared values below

// One reading sent through the queue
struct Reading
{
    char source; // 'V' = vitals, 'B' = blood pressure, 'E' = environment
    float v1, v2, v3;
};

// A sampling command sent through rateQueue
struct RateCommand
{
    char kind; // 'S' = set seconds, 'A' = auto mode on/off
    int value;
};

// The newest value of everything
struct Latest
{
    float hr, spo2, bodyTemp, sys, dia, roomTemp, aqi, o2;
};
Latest latest = {0, 0, 0, 0, 0, 0, 0, 0};

// One saved set of values, stored while offline
struct Snapshot
{
    unsigned long seconds; // seconds since the ESP32 started
    float hr, spo2, bodyTemp, sys, dia, roomTemp, aqi, o2;
};

// Running totals for one measurement, used for the summary
struct Stat
{
    float sum = 0;
    float lowest = 1e9;
    float highest = -1e9;
    int count = 0;
};
Stat hrStat, spo2Stat, bodyTempStat, roomTempStat, o2Stat, aqiStat;

// Dosage values. Only the dose task changes currentDose.
volatile int targetDose = 0;          // what the doctor asked for (mg/hr)
volatile int currentDose = 0;         // what the pump is really giving (mg/hr)
volatile int doseLevel = 0;           // 0 = normal, 1 = warning, 2 = critical
volatile bool confirmed = false;      // doctor pressed Confirm
volatile bool waitingConfirm = false; // a critical dose is waiting for Confirm

// Bed values. Only the bed task changes currentAngle.
volatile int targetAngle = BED_SLEEP;  // where the bed should go (degrees)
volatile int currentAngle = BED_SLEEP; // where the bed is now
volatile bool bedAuto = false;         // true = the ESP32 chooses the angle

// Sampling values. Only the sampling task changes these.
volatile int sampleSeconds = SAMPLE_FAST; // seconds between sensor readings
volatile bool rateAuto = false;           // true = the ESP32 chooses the interval

// Connection health. Only the MQTT task changes connState and failType.
volatile int connState = STATE_DEGRADED;
volatile int failType = FAIL_WIFI;
volatile bool simWifiDown = false;  // set by the Wi-Fi fault button
volatile bool simMqttDown = false;  // set by the MQTT fault button
volatile bool resetBackoff = false; // start the retry waits again

// Adds one new value to a measurement's totals
void addSample(Stat &s, float value)
{
    s.sum += value;
    s.count++;
    if (value < s.lowest)
        s.lowest = value;
    if (value > s.highest)
        s.highest = value;
}

const char *levelName(int level)
{
    if (level == 0)
        return "NORMAL";
    if (level == 1)
        return "WARNING";
    return "CRITICAL";
}

const char *stateName(int state)
{
    if (state == STATE_ONLINE)
        return "ONLINE";
    if (state == STATE_DEGRADED)
        return "DEGRADED";
    return "OFFLINE";
}

const char *failName(int fail)
{
    if (fail == FAIL_WIFI)
        return "wifi";
    if (fail == FAIL_MQTT)
        return "mqtt";
    if (fail == FAIL_MEMORY)
        return "memory";
    return "none";
}

// Waits for the current sampling interval. It waits in 100 ms slices and
// re-reads sampleSeconds each time, so a new interval applies almost at once.
void waitForNextSample()
{
    int waited = 0; // counted in 100 ms steps
    while (waited < sampleSeconds * 10)
    {
        esp_task_wdt_reset();
        vTaskDelay(100 / portTICK_PERIOD_MS);
        waited++;
    }
}

// Buzzer helpers (the tone setup differs between ESP32 core versions)
void buzzerSetup()
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(BUZZER_PIN, 2000, 8);
#else
    ledcSetup(0, 2000, 8);
    ledcAttachPin(BUZZER_PIN, 0);
#endif
}

void buzzerTone(int hz)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWriteTone(BUZZER_PIN, hz);
#else
    ledcWriteTone(0, hz);
#endif
}

void buzzerOn() { buzzerTone(2000); }
void buzzerOff() { buzzerTone(0); }

// Fake heart rate, oxygen in blood and body temperature, once per sampling interval
void vitalsTask(void *pv)
{
    esp_task_wdt_add(NULL);
    int rounds = 0;
    for (;;)
    {
        Reading r = {'V', (float)random(60, 100), (float)random(94, 100),
                     random(360, 392) / 10.0};
        xQueueSend(dataQueue, &r, 0);
        Serial.println("[sample] vitals");
#if SIMULATE_HANG
        rounds++;
        if (rounds > 3)
        {
            Serial.println("vitalsTask stuck on purpose (test)");
            for (;;)
                vTaskDelay(1000 / portTICK_PERIOD_MS);
        }
#endif
        waitForNextSample();
    }
}

// Fake blood pressure, once per sampling interval
void bpTask(void *pv)
{
    esp_task_wdt_add(NULL);
    for (;;)
    {
        Reading r = {'B', (float)random(105, 150), (float)random(65, 95), 0};
        xQueueSend(dataQueue, &r, 0);
        waitForNextSample();
    }
}

// Fake room temperature, air quality and oxygen in the room, once per sampling interval
void envTask(void *pv)
{
    esp_task_wdt_add(NULL);
    for (;;)
    {
        Reading r = {'E', random(220, 300) / 10.0, (float)random(20, 150),
                     random(190, 215) / 10.0};
        xQueueSend(dataQueue, &r, 0);
        Serial.println("[sample] environment");
        waitForNextSample();
    }
}

// Handles sampling commands from the dashboard. In auto mode it picks the
// interval from the vitals: fast when something is abnormal, slow when stable.
void samplingTask(void *pv)
{
    esp_task_wdt_add(NULL);
    RateCommand cmd;
    int timer = 0;

    for (;;)
    {
        // Read every command waiting in the queue
        while (xQueueReceive(rateQueue, &cmd, 0) == pdTRUE)
        {
            if (cmd.kind == 'S')
            {
                sampleSeconds = constrain(cmd.value, SAMPLE_MIN, SAMPLE_MAX);
                rateAuto = false; // a manual value switches auto off
                Serial.printf("Sampling interval set to %d s (manual)\n", (int)sampleSeconds);
            }
            else if (cmd.kind == 'A')
            {
                rateAuto = (cmd.value == 1);
                Serial.printf("Auto sampling: %s\n", rateAuto ? "ON" : "OFF");
            }
        }

        // Auto mode: check the newest vitals about once a second
        if (rateAuto)
        {
            timer++;
            if (timer >= 5)
            { // 5 x 200 ms = 1 second
                timer = 0;

                xSemaphoreTake(dataMutex, portMAX_DELAY);
                float hr = latest.hr;
                float spo2 = latest.spo2;
                float temp = latest.bodyTemp;
                xSemaphoreGive(dataMutex);

                if (spo2 > 0)
                { // wait until the first reading arrives
                    bool abnormal = (hr > HR_MAX) || (spo2 < SPO2_MIN) || (temp > BODYTEMP_MAX);
                    int wanted = abnormal ? SAMPLE_FAST : SAMPLE_SLOW;
                    if (wanted != sampleSeconds)
                    {
                        sampleSeconds = wanted;
                        Serial.printf("Auto sampling: %d s (%s)\n", wanted,
                                      abnormal ? "abnormal" : "stable");
                    }
                }
            }
        }

        esp_task_wdt_reset();
        vTaskDelay(200 / portTICK_PERIOD_MS);
    }
}

// Sleeps until woken, then blinks the LED
void alertTask(void *pv)
{
    pinMode(2, OUTPUT);
    for (;;)
    {
        if (xSemaphoreTake(alertSem, portMAX_DELAY) == pdTRUE)
        {
            Serial.println("!! ALERT: abnormal vitals");
            for (int i = 0; i < 6; i++)
            {
                digitalWrite(2, !digitalRead(2));
                vTaskDelay(150 / portTICK_PERIOD_MS);
            }
            digitalWrite(2, LOW);
        }
    }
}

// Moves the real dose toward the requested dose safely and runs the alarm.
// Runs every 100 ms: the dose moves once a second, the LED blinks every 100 ms.
void doseTask(void *pv)
{
    esp_task_wdt_add(NULL);
    pinMode(DOSE_LED_PIN, OUTPUT);

    int tick = 0;
    bool blinkOn = false;
    bool doseBuzzing = false; // true while this task owns the buzzer

    for (;;)
    {
        tick++;
        if (tick >= 10)
        { // once a second
            tick = 0;
            int want = targetDose;
            waitingConfirm = false;

            // Above the critical limit the dose stays capped until Confirm is pressed
            if (want > DOSE_CRITICAL && !confirmed)
            {
                want = DOSE_CRITICAL;
                waitingConfirm = true;
            }

            if (want < currentDose)
            {
                currentDose = want; // lowering the dose is allowed at once
            }
            else if (want > currentDose)
            {
                currentDose = min(want, currentDose + DOSE_MAX_RISE); // raising is limited
            }
        }

        if (currentDose > DOSE_CRITICAL)
            doseLevel = 2;
        else if (currentDose > DOSE_WARNING)
            doseLevel = 1;
        else
            doseLevel = 0;

        if (doseLevel == 2)
        { // critical: fast blink plus beep
            blinkOn = !blinkOn;
            digitalWrite(DOSE_LED_PIN, blinkOn);
            if (blinkOn)
                buzzerOn();
            else
                buzzerOff();
            doseBuzzing = true;
        }
        else
        {
            blinkOn = false;
            digitalWrite(DOSE_LED_PIN, LOW);
            if (doseBuzzing)
            { // only silence the buzzer if we turned it on
                buzzerOff();
                doseBuzzing = false;
            }
        }

        esp_task_wdt_reset();
        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
}

// Moves the bed toward the target a few degrees at a time, so it never jumps.
// In auto mode it picks the target from the simulated patient condition.
void bedTask(void *pv)
{
    esp_task_wdt_add(NULL);
    bedServo.setPeriodHertz(50);
    bedServo.attach(BED_SERVO_PIN, 500, 2400);
    bedServo.write(currentAngle);

    int autoTimer = 0;

    for (;;)
    {
        // Auto mode: look at the vitals about every 2 seconds
        if (bedAuto)
        {
            autoTimer++;
            if (autoTimer >= 67)
            { // 67 x 30 ms = about 2 seconds
                autoTimer = 0;

                xSemaphoreTake(dataMutex, portMAX_DELAY);
                float hr = latest.hr;
                float spo2 = latest.spo2;
                xSemaphoreGive(dataMutex);

                if (spo2 > 0)
                { // wait until the first reading arrives
                    if (spo2 < SPO2_MIN && hr > HR_MAX)
                        targetAngle = BED_EMERGENCY;
                    else if (spo2 < SPO2_MIN)
                        targetAngle = BED_BREATHING;
                    else
                        targetAngle = BED_SLEEP;
                }
            }
        }

        // Normal moves are 1 degree per step. Going to the emergency angle is faster.
        int step = (targetAngle == BED_EMERGENCY) ? 3 : 1;
        int before = currentAngle;

        if (currentAngle < targetAngle)
        {
            currentAngle = min((int)targetAngle, currentAngle + step);
        }
        else if (currentAngle > targetAngle)
        {
            currentAngle = max((int)targetAngle, currentAngle - step);
        }
        if (currentAngle != before)
            bedServo.write(currentAngle);

        esp_task_wdt_reset();
        vTaskDelay(30 / portTICK_PERIOD_MS);
    }
}

// Two push buttons that simulate failures, because Wokwi cannot cut Wi-Fi on demand.
// Each press switches the failure on or off.
void faultButtonsTask(void *pv)
{
    pinMode(WIFI_FAULT_PIN, INPUT_PULLUP);
    pinMode(MQTT_FAULT_PIN, INPUT_PULLUP);
    bool wifiWasPressed = false;
    bool mqttWasPressed = false;

    for (;;)
    {
        bool wifiPressed = (digitalRead(WIFI_FAULT_PIN) == LOW);
        bool mqttPressed = (digitalRead(MQTT_FAULT_PIN) == LOW);

        if (wifiPressed && !wifiWasPressed)
        {
            simWifiDown = !simWifiDown;
            if (!simWifiDown)
                resetBackoff = true;
            Serial.printf("Simulated Wi-Fi failure: %s\n", simWifiDown ? "ON" : "OFF");
        }
        if (mqttPressed && !mqttWasPressed)
        {
            simMqttDown = !simMqttDown;
            if (!simMqttDown)
                resetBackoff = true;
            Serial.printf("Simulated MQTT failure: %s\n", simMqttDown ? "ON" : "OFF");
        }

        wifiWasPressed = wifiPressed;
        mqttWasPressed = mqttPressed;
        vTaskDelay(50 / portTICK_PERIOD_MS);
    }
}

// Warns with the buzzer while OFFLINE. The pattern shows the failure type:
// Wi-Fi lost = two short low beeps, broker lost = one long higher beep.
// The dose alarm keeps priority, so this stays quiet while the dose is critical.
void offlineAlertTask(void *pv)
{
    for (;;)
    {
        if (connState == STATE_OFFLINE && doseLevel != 2)
        {
            if (failType == FAIL_WIFI)
            {
                for (int i = 0; i < 2; i++)
                {
                    buzzerTone(800);
                    vTaskDelay(150 / portTICK_PERIOD_MS);
                    buzzerOff();
                    vTaskDelay(150 / portTICK_PERIOD_MS);
                }
            }
            else if (failType == FAIL_MQTT)
            {
                buzzerTone(1500);
                vTaskDelay(700 / portTICK_PERIOD_MS);
                buzzerOff();
            }
            // Wait about 8 seconds before the next warning, but stop early if the state changes
            for (int i = 0; i < 80 && connState == STATE_OFFLINE; i++)
            {
                vTaskDelay(100 / portTICK_PERIOD_MS);
            }
        }
        else
        {
            vTaskDelay(200 / portTICK_PERIOD_MS);
        }
    }
}

// Writes a text list of everything outside its limit. Returns true if anything is.
bool buildAlerts(const Latest &d, char *out, size_t n)
{
    out[0] = 0;
    if (d.hr > HR_MAX)
        strncat(out, "HR high; ", n - strlen(out) - 1);
    if (d.spo2 > 0 && d.spo2 < SPO2_MIN)
        strncat(out, "SpO2 low; ", n - strlen(out) - 1);
    if (d.bodyTemp > BODYTEMP_MAX)
        strncat(out, "Body temp high; ", n - strlen(out) - 1);
    if (d.roomTemp > ROOMTEMP_MAX)
        strncat(out, "Room temp high; ", n - strlen(out) - 1);
    if (d.o2 > 0 && d.o2 < O2_MIN)
        strncat(out, "O2 low; ", n - strlen(out) - 1);
    if (d.aqi > AQI_MAX)
        strncat(out, "AQI poor; ", n - strlen(out) - 1);
    return out[0] != 0;
}

// Sends average, lowest and highest values, then starts counting again
void publishSummary()
{
    Stat hr, spo2, bt, rt, o2, aqi;

    // Copy the totals and reset them while holding the key
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    hr = hrStat;
    spo2 = spo2Stat;
    bt = bodyTempStat;
    rt = roomTempStat;
    o2 = o2Stat;
    aqi = aqiStat;
    hrStat = spo2Stat = bodyTempStat = roomTempStat = o2Stat = aqiStat = Stat();
    xSemaphoreGive(dataMutex);

    if (hr.count == 0 || rt.count == 0)
        return; // nothing collected yet

    char med[160], fac[160];
    snprintf(med, sizeof(med),
             "{\"hr_avg\":%.0f,\"hr_min\":%.0f,\"hr_max\":%.0f,"
             "\"spo2_avg\":%.0f,\"spo2_min\":%.0f,"
             "\"temp_avg\":%.1f,\"temp_max\":%.1f}",
             hr.sum / hr.count, hr.lowest, hr.highest,
             spo2.sum / spo2.count, spo2.lowest,
             bt.sum / bt.count, bt.highest);
    snprintf(fac, sizeof(fac),
             "{\"temp_avg\":%.1f,\"temp_max\":%.1f,"
             "\"o2_avg\":%.1f,\"o2_min\":%.1f,"
             "\"aqi_avg\":%.0f,\"aqi_max\":%.0f}",
             rt.sum / rt.count, rt.highest,
             o2.sum / o2.count, o2.lowest,
             aqi.sum / aqi.count, aqi.highest);

    mqtt.publish("aashi001/hms/summary/medical", med);
    mqtt.publish("aashi001/hms/summary/facility", fac);
    Serial.printf("Summary medical: %s\nSummary facility: %s\n", med, fac);
}

// Sends the readings saved while offline, oldest first. A reading is removed
// from the buffer only after it was sent, so nothing is lost if the link drops again.
int syncBacklog()
{
    Snapshot s;
    int sent = 0;

    while (xQueuePeek(offlineQueue, &s, 0) == pdTRUE)
    {
        char msg[160];
        snprintf(msg, sizeof(msg),
                 "{\"t\":%lu,\"hr\":%.0f,\"spo2\":%.0f,\"temp\":%.1f,\"sys\":%.0f,"
                 "\"dia\":%.0f,\"room\":%.1f,\"o2\":%.1f,\"aqi\":%.0f}",
                 s.seconds, s.hr, s.spo2, s.bodyTemp, s.sys, s.dia,
                 s.roomTemp, s.o2, s.aqi);

        if (!mqtt.publish("aashi001/hms/backlog", msg))
        {
            Serial.println("Sync interrupted, will try again");
            break;
        }
        xQueueReceive(offlineQueue, &s, 0); // now it is safe to remove it
        sent++;
        mqtt.loop();
        esp_task_wdt_reset();
        vTaskDelay(50 / portTICK_PERIOD_MS);
    }

    if (sent > 0)
        Serial.printf("Synced %d buffered readings\n", sent);
    return sent;
}

// Runs whenever a message arrives from the dashboard
void onMessage(char *topic, byte *payload, unsigned int length)
{
    char text[16] = {0};
    if (length >= sizeof(text))
        length = sizeof(text) - 1;
    memcpy(text, payload, length);

    if (strcmp(topic, "aashi001/hms/dosage/set") == 0)
    {
        targetDose = constrain(atoi(text), 0, 100);
        confirmed = false; // every new request needs its own Confirm
        Serial.printf("Dose requested: %d mg/hr\n", (int)targetDose);
    }
    else if (strcmp(topic, "aashi001/hms/dosage/confirm") == 0)
    {
        confirmed = true;
        Serial.println("Confirm pressed");
    }
    else if (strcmp(topic, "aashi001/hms/bed/set") == 0)
    {
        targetAngle = constrain(atoi(text), 0, 90);
        bedAuto = false; // a manual command switches auto off
        Serial.printf("Bed angle requested: %d\n", (int)targetAngle);
    }
    else if (strcmp(topic, "aashi001/hms/bed/mode") == 0)
    {
        bedAuto = false;
        if (strcmp(text, "sleep") == 0)
            targetAngle = BED_SLEEP;
        else if (strcmp(text, "breathing") == 0)
            targetAngle = BED_BREATHING;
        else if (strcmp(text, "emergency") == 0)
            targetAngle = BED_EMERGENCY;
        Serial.printf("Bed mode: %s\n", text);
    }
    else if (strcmp(topic, "aashi001/hms/bed/auto") == 0)
    {
        bedAuto = (text[0] == '1');
        Serial.printf("Bed auto mode: %s\n", bedAuto ? "ON" : "OFF");
    }
    else if (strcmp(topic, "aashi001/hms/rate/set") == 0)
    {
        RateCommand cmd = {'S', atoi(text)}; // the sampling task applies it
        xQueueSend(rateQueue, &cmd, 0);
    }
    else if (strcmp(topic, "aashi001/hms/rate/auto") == 0)
    {
        RateCommand cmd = {'A', (text[0] == '1') ? 1 : 0};
        xQueueSend(rateQueue, &cmd, 0);
    }
}

// Subscribes to every dashboard command topic (needed after each reconnect)
void subscribeAll()
{
    mqtt.subscribe("aashi001/hms/dosage/set");
    mqtt.subscribe("aashi001/hms/dosage/confirm");
    mqtt.subscribe("aashi001/hms/bed/set");
    mqtt.subscribe("aashi001/hms/bed/mode");
    mqtt.subscribe("aashi001/hms/bed/auto");
    mqtt.subscribe("aashi001/hms/rate/set");
    mqtt.subscribe("aashi001/hms/rate/auto");
}

// Watches Wi-Fi, the broker and memory every 100 ms, keeps connState up to date,
// retries with growing waits, and every 5 seconds either publishes (online)
// or saves the readings to the buffer (not online).
void mqttTask(void *pv)
{
    esp_task_wdt_add(NULL);
    WiFi.mode(WIFI_STA);
    WiFi.begin("Wokwi-GUEST", "", 6);
    mqtt.setServer("broker.hivemq.com", 1883);
    mqtt.setCallback(onMessage);
    mqtt.setSocketTimeout(4); // do not block for long on a dead broker

    unsigned long problemSince = millis(); // when the current problem began (0 = none)
    unsigned long nextTry = millis() + RETRY_START_S * 1000UL;
    int retrySeconds = RETRY_START_S;
    int tick = 0;
    int roundsSinceSummary = 0;
    bool wasWifiUp = false;
    int lastState = -1;

    for (;;)
    {
        esp_task_wdt_reset();

        // Apply the simulated failures from the push buttons
        if (simWifiDown && WiFi.status() == WL_CONNECTED)
            WiFi.disconnect();
        if (simMqttDown && mqtt.connected())
            mqtt.disconnect();

        if (resetBackoff)
        { // a failure was switched off: retry at once
            resetBackoff = false;
            retrySeconds = RETRY_START_S;
            nextTry = millis();
        }

        // 1. Find out what is wrong, if anything
        bool wifiUp = (WiFi.status() == WL_CONNECTED);
        bool mqttUp = wifiUp && mqtt.connected();

        int fail = FAIL_NONE;
        if (!wifiUp)
            fail = FAIL_WIFI;
        else if (!mqttUp)
            fail = FAIL_MQTT;
        else if (ESP.getFreeHeap() < LOW_HEAP_BYTES)
            fail = FAIL_MEMORY;

        // 2. Choose the state
        if (fail == FAIL_NONE)
        {
            connState = STATE_ONLINE;
            problemSince = 0;
            retrySeconds = RETRY_START_S;
        }
        else if (fail == FAIL_MEMORY)
        {
            connState = STATE_DEGRADED; // connected, but the system is unhealthy
        }
        else
        {
            if (problemSince == 0)
                problemSince = millis();
            connState = (millis() - problemSince < GRACE_MS) ? STATE_DEGRADED : STATE_OFFLINE;
        }
        failType = fail;

        if (connState != lastState)
        {
            Serial.printf("State: %s (%s)\n", stateName(connState), failName(failType));
            lastState = connState;
        }

        // 3. Try to reconnect, waiting longer after each failed attempt (5, 10, 20, 40, 60 s)
        if (wifiUp && !wasWifiUp)
            nextTry = millis(); // Wi-Fi just came back: try the broker now
        wasWifiUp = wifiUp;

        if ((fail == FAIL_WIFI || fail == FAIL_MQTT) && millis() >= nextTry)
        {
            if (fail == FAIL_WIFI)
            {
                if (!simWifiDown)
                {
                    WiFi.disconnect();
                    WiFi.begin("Wokwi-GUEST", "", 6);
                }
                Serial.printf("Wi-Fi retry (next wait %d s)\n", retrySeconds);
            }
            else if (!simMqttDown)
            {
                String id = "esp32-aashi-" + String(random(0xffff), HEX);
                if (mqtt.connect(id.c_str()))
                {
                    Serial.println("MQTT connected");
                    subscribeAll();
                }
                else
                {
                    Serial.printf("MQTT retry failed (next wait %d s)\n", retrySeconds);
                }
            }
            nextTry = millis() + retrySeconds * 1000UL;
            retrySeconds = min(retrySeconds * 2, (int)RETRY_MAX_S);
        }

        // 4. Listen for dashboard messages
        if (mqtt.connected())
            mqtt.loop();

        // 5. Every 5 seconds: publish, or save to the buffer
        tick++;
        if (tick >= 50)
        {
            tick = 0;

            Latest copy;
            xSemaphoreTake(dataMutex, portMAX_DELAY);
            copy = latest;
            xSemaphoreGive(dataMutex);

            bool online = (WiFi.status() == WL_CONNECTED) && mqtt.connected();

            if (online)
            {
                syncBacklog(); // send anything saved while offline first

                char med[120], fac[100], alerts[100], dose[120], bed[100], rate[80], health[100];

                snprintf(med, sizeof(med),
                         "{\"hr\":%.0f,\"spo2\":%.0f,\"temp\":%.1f,\"sys\":%.0f,\"dia\":%.0f}",
                         copy.hr, copy.spo2, copy.bodyTemp, copy.sys, copy.dia);
                mqtt.publish("aashi001/hms/medical", med);

                snprintf(fac, sizeof(fac),
                         "{\"temp\":%.1f,\"o2\":%.1f,\"aqi\":%.0f}",
                         copy.roomTemp, copy.o2, copy.aqi);
                mqtt.publish("aashi001/hms/facility", fac);

                snprintf(dose, sizeof(dose),
                         "{\"target\":%d,\"current\":%d,\"level\":\"%s\",\"confirm_needed\":%s}",
                         (int)targetDose, (int)currentDose, levelName(doseLevel),
                         waitingConfirm ? "true" : "false");
                mqtt.publish("aashi001/hms/dosage/status", dose);

                snprintf(bed, sizeof(bed),
                         "{\"target\":%d,\"angle\":%d,\"mode\":\"%s\"}",
                         (int)targetAngle, (int)currentAngle, bedAuto ? "auto" : "manual");
                mqtt.publish("aashi001/hms/bed/status", bed);

                snprintf(rate, sizeof(rate),
                         "{\"seconds\":%d,\"mode\":\"%s\"}",
                         (int)sampleSeconds, rateAuto ? "auto" : "manual");
                mqtt.publish("aashi001/hms/rate/status", rate);

                snprintf(health, sizeof(health),
                         "{\"state\":\"%s\",\"fail\":\"%s\",\"buffered\":%d}",
                         stateName(connState), failName(failType),
                         (int)uxQueueMessagesWaiting(offlineQueue));
                mqtt.publish("aashi001/hms/system/status", health);

                Serial.printf("Medical: %s\nFacility: %s\nDosage: %s\nBed: %s\nRate: %s\nSystem: %s\n",
                              med, fac, dose, bed, rate, health);

                if (buildAlerts(copy, alerts, sizeof(alerts)))
                {
                    mqtt.publish("aashi001/hms/alerts", alerts);
                    Serial.printf("Alerts: %s\n", alerts);
                }

                roundsSinceSummary++;
                if (roundsSinceSummary >= SUMMARY_EVERY_LOOPS)
                {
                    roundsSinceSummary = 0;
                    publishSummary();
                }
            }
            else
            {
                // No connection: keep the readings instead of losing them
                Snapshot s = {millis() / 1000, copy.hr, copy.spo2, copy.bodyTemp, copy.sys,
                              copy.dia, copy.roomTemp, copy.aqi, copy.o2};
                if (uxQueueSpacesAvailable(offlineQueue) == 0)
                {
                    Snapshot oldest;
                    xQueueReceive(offlineQueue, &oldest, 0); // buffer full: drop the oldest
                    Serial.println("Buffer full, oldest reading dropped");
                }
                xQueueSend(offlineQueue, &s, 0);
                Serial.printf("Offline: reading saved (%d in buffer)\n",
                              (int)uxQueueMessagesWaiting(offlineQueue));
            }
        }

        vTaskDelay(100 / portTICK_PERIOD_MS);
    }
}

// Takes readings from the queue, updates the shared values and redraws the OLED.
// It redraws 5 times a second so the dose and bed changes show up quickly.
void displayTask(void *pv)
{
    Reading r;
    for (;;)
    {
        bool gotReading = (xQueueReceive(dataQueue, &r, 200 / portTICK_PERIOD_MS) == pdTRUE);
        Latest copy;

        xSemaphoreTake(dataMutex, portMAX_DELAY);
        if (gotReading)
        {
            if (r.source == 'V')
            {
                latest.hr = r.v1;
                latest.spo2 = r.v2;
                latest.bodyTemp = r.v3;
                addSample(hrStat, r.v1);
                addSample(spo2Stat, r.v2);
                addSample(bodyTempStat, r.v3);
            }
            else if (r.source == 'B')
            {
                latest.sys = r.v1;
                latest.dia = r.v2;
            }
            else
            {
                latest.roomTemp = r.v1;
                latest.aqi = r.v2;
                latest.o2 = r.v3;
                addSample(roomTempStat, r.v1);
                addSample(aqiStat, r.v2);
                addSample(o2Stat, r.v3);
            }
        }
        copy = latest;
        xSemaphoreGive(dataMutex);

        // Wake the alert task if heart rate or SpO2 is outside its limit
        if (gotReading && r.source == 'V' && (copy.hr > HR_MAX || copy.spo2 < SPO2_MIN))
        {
            xSemaphoreGive(alertSem);
        }

        // 8 lines is all the screen can hold. The first line shows the connection state.
        oled.clearDisplay();
        oled.setCursor(0, 0);
        if (connState == STATE_OFFLINE)
        {
            oled.printf("LOGGING OFFLINE %d\n", (int)uxQueueMessagesWaiting(offlineQueue));
        }
        else if (connState == STATE_DEGRADED)
        {
            oled.println("DEGRADED-RETRYING");
        }
        else
        {
            oled.println("PATIENT (simulated)");
        }
        oled.printf("HR:%.0f SpO2:%.0f%%\n", copy.hr, copy.spo2);
        oled.printf("BP:%.0f/%.0f T:%.1fC\n", copy.sys, copy.dia, copy.bodyTemp);
        oled.printf("Room T:%.1f O2:%.1f\n", copy.roomTemp, copy.o2);
        oled.printf("AQI:%.0f RATE:%ds %s\n", copy.aqi, (int)sampleSeconds,
                    rateAuto ? "AUTO" : "MAN");
        oled.printf("DOSE:%d (req %d)\n", (int)currentDose, (int)targetDose);
        oled.println(waitingConfirm ? "CONFIRM NEEDED" : levelName(doseLevel));
        oled.printf("BED:%d>%d %s\n", (int)currentAngle, (int)targetAngle,
                    bedAuto ? "AUTO" : "MAN");
        oled.display();
    }
}

void setup()
{
    Serial.begin(115200);

    // Watchdog: restart the chip if a registered task is silent for 20 seconds
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_config_t wdt_cfg = {
        .timeout_ms = 20000,
        .idle_core_mask = 0,
        .trigger_panic = true};
    esp_task_wdt_reconfigure(&wdt_cfg);
#else
    esp_task_wdt_init(20, true);
#endif

    Wire.begin(21, 22);
    if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C))
    {
        Serial.println("OLED not found - check wiring");
    }
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);

    buzzerSetup(); // shared by the dose alarm and the offline alerts

    dataQueue = xQueueCreate(10, sizeof(Reading));
    rateQueue = xQueueCreate(5, sizeof(RateCommand));
    offlineQueue = xQueueCreate(BUFFER_SIZE, sizeof(Snapshot));
    alertSem = xSemaphoreCreateBinary();
    dataMutex = xSemaphoreCreateMutex();

    xTaskCreate(vitalsTask, "Vitals", 2048, NULL, 2, NULL);
    xTaskCreate(bpTask, "BP", 2048, NULL, 2, NULL);
    xTaskCreate(envTask, "Env", 2048, NULL, 2, NULL);
    xTaskCreate(samplingTask, "Sampling", 3072, NULL, 2, NULL);
    xTaskCreate(alertTask, "Alert", 2048, NULL, 3, NULL);
    xTaskCreate(doseTask, "Dose", 3072, NULL, 2, NULL);
    xTaskCreate(bedTask, "Bed", 3072, NULL, 2, NULL);
    xTaskCreate(faultButtonsTask, "Faults", 2048, NULL, 1, NULL);
    xTaskCreate(offlineAlertTask, "OffAlert", 2048, NULL, 2, NULL);
    xTaskCreate(mqttTask, "MQTT", 8192, NULL, 2, NULL);
    xTaskCreate(displayTask, "Display", 4096, NULL, 1, NULL);
}

void loop() {}