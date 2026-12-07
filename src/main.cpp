
#define ENABLE_USER_AUTH
#define ENABLE_FIRESTORE

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <FirebaseClient.h>
#include <esp_system.h>

// =====================================================
// 1. WIFI CREDENTIALS
// =====================================================

const char* WIFI_SSID = "HelloWorld";
const char* WIFI_PASSWORD = "12345677";

// =====================================================
// 2. EMQX CLOUD MQTT CONFIGURATION
// =====================================================

// Copy the hostname from EMQX Deployment Overview.
// Do not include https:// or mqtts://

const char* MQTT_BROKER =
    "k1f28fcf.ala.asia-southeast1.emqxsl.com";

const int MQTT_PORT = 8883;

const char* MQTT_USERNAME =
    "esp32_node_1";

const char* MQTT_PASSWORD =
    "esp32";

const char* MQTT_TOPIC =
    "fyp/transformer/test";

// =====================================================
// 3. FIREBASE CONFIGURATION
// =====================================================

const char* WEB_API_KEY =
    "AIzaSyBnqgGUmJbyc4Fh9GZxxbGuGY2zEz0KWKM";

const char* FIREBASE_PROJECT_ID =
    "fyp-thermal";

const char* USER_EMAIL =
    "esp32@fyp.local";

const char* USER_PASSWORD =
    "eesp32";

// =====================================================
// 4. NETWORK CLIENTS
// =====================================================

// Separate TLS clients for MQTT and Firebase

WiFiClientSecure mqttTlsClient;
WiFiClientSecure firebaseTlsClient;

// MQTT client
PubSubClient mqttClient(mqttTlsClient);

// Firebase client
using AsyncClient = AsyncClientClass;

AsyncClient aClient(firebaseTlsClient);

UserAuth user_auth(
    WEB_API_KEY,
    USER_EMAIL,
    USER_PASSWORD
);

FirebaseApp app;
Firestore::Documents Docs;

// =====================================================
// 5. TIMING AND DEVICE CONFIGURATION
// =====================================================

const unsigned long SEND_INTERVAL = 10000;
const unsigned long MQTT_RECONNECT_INTERVAL = 5000;
const unsigned long WIFI_RECONNECT_INTERVAL = 10000;

unsigned long lastSendTime = 0;
unsigned long lastMqttAttempt = 0;
unsigned long lastWifiAttempt = 0;

String deviceId;
String bootId;

uint32_t captureCounter = 0;

// =====================================================
// 6. FIREBASE CALLBACK
// =====================================================

void processData(AsyncResult &aResult) {

    if (aResult.isEvent()) {
        Serial.printf(
            "Event [%s]: %s\n",
            aResult.uid().c_str(),
            aResult.eventLog().message().c_str()
        );
    }

    if (aResult.isDebug()) {
        Serial.printf(
            "Debug [%s]: %s\n",
            aResult.uid().c_str(),
            aResult.debug().c_str()
        );
    }

    if (aResult.isError()) {
        Serial.printf(
            "Firestore Error [%s]: %s (code %d)\n",
            aResult.uid().c_str(),
            aResult.error().message().c_str(),
            aResult.error().code()
        );
    }

    if (aResult.available()) {
        Serial.printf(
            "Firestore Response [%s]: %s\n",
            aResult.uid().c_str(),
            aResult.c_str()
        );
    }
}

// =====================================================
// 7. WIFI CONNECTION
// =====================================================

void connectWiFi() {

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.print("Connecting to Wi-Fi");

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWi-Fi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
}

// =====================================================
// 8. MQTT CONNECTION
// =====================================================

void maintainMQTT() {

    unsigned long now = millis();

    if (!mqttClient.connected()) {

        if (now - lastMqttAttempt >= MQTT_RECONNECT_INTERVAL) {

            lastMqttAttempt = now;

            Serial.print("Connecting to EMQX Cloud...");

            // Keep client ID below the traditional
            // MQTT 3.1.1 23-character compatibility limit.
            String clientId = "ESP32-" + deviceId;

            if (mqttClient.connect(
                    clientId.c_str(),
                    MQTT_USERNAME,
                    MQTT_PASSWORD
                )) {

                Serial.println("Connected!");

            } else {

                Serial.print("Connection failed. MQTT state: ");
                Serial.println(mqttClient.state());
            }
        }

    } else {

        mqttClient.loop();
    }
}

// =====================================================
// 9. NETWORK RECONNECTION MANAGEMENT
// =====================================================

void maintainConnections() {

    unsigned long now = millis();

    // Check Wi-Fi
    if (WiFi.status() != WL_CONNECTED) {

        if (now - lastWifiAttempt >= WIFI_RECONNECT_INTERVAL) {

            lastWifiAttempt = now;

            Serial.println("Wi-Fi disconnected. Reconnecting...");

            WiFi.reconnect();
        }

        return;
    }

    // Check MQTT
    maintainMQTT();
}

// =====================================================
// 10. MEASUREMENT TRANSMISSION
// =====================================================

void sendMeasurement() {

    // -------------------------------------------------
    // A. TEST SENSOR VALUES
    // Replace these with actual Thermal-44 readings later.
    // -------------------------------------------------

    float maxTemp = 38.8;
    float avgTemp = 28.7;

    bool anomalyDetected = false;

    const char* status = "Hello from ESP32";

    unsigned long uptimeMs = millis();

    // -------------------------------------------------
    // B. GENERATE UNIQUE CAPTURE ID
    // -------------------------------------------------

    String captureId =
        "MSB5_" +
        deviceId +
        "_" +
        bootId +
        "_" +
        String(captureCounter++);

    Serial.println("\n================================");
    Serial.println("NEW MEASUREMENT");
    Serial.println("================================");

    Serial.print("Capture ID: ");
    Serial.println(captureId);

    // -------------------------------------------------
    // C. PREPARE MQTT JSON PAYLOAD
    // -------------------------------------------------

    char payload[384];

    int payloadLength = snprintf(
        payload,
        sizeof(payload),

        "{"
        "\"capture_id\":\"%s\","
        "\"device_id\":\"%s\","
        "\"uptime_ms\":%lu,"
        "\"max_temp\":%.2f,"
        "\"avg_temp\":%.2f,"
        "\"anomaly_detected\":%s,"
        "\"status\":\"%s\""
        "}",

        captureId.c_str(),
        deviceId.c_str(),
        (unsigned long)uptimeMs,
        maxTemp,
        avgTemp,
        anomalyDetected ? "true" : "false",
        status
    );

    // -------------------------------------------------
    // D. PUBLISH TO EMQX
    // -------------------------------------------------

    if (mqttClient.connected()) {

        if (payloadLength > 0 &&
            payloadLength < (int)sizeof(payload) &&
            mqttClient.publish(MQTT_TOPIC, payload)) {

            Serial.println("\nMQTT PUBLISH SUCCESS");

            Serial.print("Topic: ");
            Serial.println(MQTT_TOPIC);

            Serial.println(payload);

        } else {

            Serial.println("MQTT publish failed!");
        }

    } else {

        Serial.println("MQTT unavailable. Message not published.");
    }

    // -------------------------------------------------
    // E. UPLOAD TO FIRESTORE
    // -------------------------------------------------

    if (app.ready()) {

        // Create Firestore values

        Values::StringValue captureIdValue(
            captureId.c_str()
        );

        Values::StringValue deviceIdValue(
            deviceId.c_str()
        );

        Values::DoubleValue uptimeValue(
            (double)uptimeMs
        );

        Values::DoubleValue maxTempValue(maxTemp);

        Values::DoubleValue avgTempValue(avgTemp);

        Values::BooleanValue anomalyValue(
            anomalyDetected
        );

        Values::StringValue statusValue(status);

        // Construct document

        Document<Values::Value> doc(
            "capture_id",
            Values::Value(captureIdValue)
        );

        doc.add(
               "device_id",
               Values::Value(deviceIdValue)
           )
           .add(
               "uptime_ms",
               Values::Value(uptimeValue)
           )
           .add(
               "max_temp",
               Values::Value(maxTempValue)
           )
           .add(
               "avg_temp",
               Values::Value(avgTempValue)
           )
           .add(
               "anomaly_detected",
               Values::Value(anomalyValue)
           )
           .add(
               "status",
               Values::Value(statusValue)
           );

        // Collection/document path

        String documentPath =
            String("thermal_logs/") + captureId;

        Serial.println("\nUploading Firestore document...");

        Docs.createDocument(
            aClient,
            Firestore::Parent(FIREBASE_PROJECT_ID),
            documentPath,
            DocumentMask(),
            doc,
            processData,
            "createLogTask"
        );

    } else {

        Serial.println("Firebase not ready. Upload skipped.");
    }

    Serial.println("================================");
}

// =====================================================
// 11. SETUP
// =====================================================

void setup() {

    Serial.begin(115200);

    delay(1000);

    Serial.println("\n");
    Serial.println("================================");
    Serial.println("ESP32 TRANSFORMER MONITORING");
    Serial.println("MQTT + FIREBASE");
    Serial.println("================================");

    // Generate device ID using ESP32 MAC address

    deviceId = WiFi.macAddress();

    deviceId.replace(":", "");

    // Unique identifier for this boot session

    bootId = String(esp_random(), HEX);

    Serial.print("Device ID: ");
    Serial.println(deviceId);

    // -------------------------------------------------
    // CONNECT TO WIFI
    // -------------------------------------------------

    connectWiFi();

    // -------------------------------------------------
    // INITIALISE MQTT
    // -------------------------------------------------

    // Temporary TLS configuration for connectivity testing.
    // Replace with CA certificate verification before deployment.

    mqttTlsClient.setInsecure();

    mqttClient.setServer(
        MQTT_BROKER,
        MQTT_PORT
    );

    mqttClient.setKeepAlive(60);

    mqttClient.setSocketTimeout(5);

    mqttClient.setBufferSize(512);

    Serial.println("MQTT client initialised.");

    // -------------------------------------------------
    // INITIALISE FIREBASE
    // -------------------------------------------------

    // Temporary TLS configuration for connectivity testing.
    // Replace with root CA certificate verification before deployment.

    firebaseTlsClient.setInsecure();

    initializeApp(
        aClient,
        app,
        getAuth(user_auth),
        processData,
        "authTask"
    );

    app.getApp<Firestore::Documents>(Docs);

    Serial.println("Firebase client initialised.");

    lastSendTime = millis();

    Serial.println("Initialisation completed.");

}

// =====================================================
// 12. MAIN LOOP
// =====================================================

void loop() {

    // Maintain Firebase authentication and async operations

    app.loop();

    Docs.loop();

    // Maintain Wi-Fi and MQTT connections

    maintainConnections();

    // Send measurements periodically

    unsigned long now = millis();

    if (WiFi.status() == WL_CONNECTED &&
        now - lastSendTime >= SEND_INTERVAL) {

        lastSendTime = now;

        sendMeasurement();
    }

}
