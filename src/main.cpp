#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

// ==========================================
// CONFIGURATION
// ==========================================
// ถ้าจำลองใน Wokwi ต้องใช้ชื่อนี้เท่านั้น
const char* ssid = "Wokwi-GUEST";           
const char* password = "";                  

// IP Proxmox ของคุณ
const char* mqtt_server = "100.126.194.61"; 
const int mqtt_port = 1883;
const char* mqtt_topic = "sentry/detection";

// --- ส่วนของ Model AI (Uncomment เมื่อมีไฟล์ model.h) ---
// #include "model.h"

// ==========================================
// GLOBALS & OBJECTS
// ==========================================
WiFiClient espClient;
PubSubClient client(espClient);
QueueHandle_t inferenceQueue;

struct InferenceResult {
    float confidence;
    int class_id;
    unsigned long timestamp;
};

// ==========================================
// HELPER FUNCTIONS
// ==========================================
void setup_wifi() {
    delay(10);
    Serial.printf("\n[Core %d] Connecting to %s", xPortGetCoreID(), ssid);

    WiFi.mode(WIFI_STA); // สำคัญสำหรับ Wokwi
    WiFi.begin(ssid, password);

    // รอการเชื่อมต่อ (ถ้าใน Sim จะต่อติดเร็วมาก)
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWiFi connected");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
}

void reconnect() {
    // ถ้าต่อ MQTT ไม่ติด (เช่น IP ผิด หรือ Sim ออกเน็ตจริงไม่ได้) ให้ลองแค่ครั้งเดียวแล้วข้ามไปก่อน
    // เพื่อไม่ให้ระบบค้างใน Simulation
    if (!client.connected()) {
        Serial.print("Attempting MQTT connection...");
        String clientId = "ESP32Sentry-" + String(random(0xffff), HEX);
        
        if (client.connect(clientId.c_str())) {
            Serial.println("connected");
        } else {
            Serial.print("failed, rc=");
            Serial.print(client.state());
            Serial.println(" (Sim: Skipping to avoid blocking)");
        }
    }
}

// ==========================================
// TASK 1: Networking (Core 0)
// ==========================================
void TaskNetwork(void *pvParameters) {
    Serial.printf("Network Task running on Core: %d\n", xPortGetCoreID());

    setup_wifi();
    client.setServer(mqtt_server, mqtt_port);

    InferenceResult receivedData;

    for (;;) { 
        if (WiFi.status() != WL_CONNECTED) setup_wifi();
        
        // พยายามต่อ MQTT (ใน Sim อาจจะต่อไม่ได้ถ้า IP เป็น Private Network แต่ Code จะไม่ค้าง)
        if (!client.connected()) reconnect();
        client.loop();

        // รอรับข้อมูลจาก Queue
        if (xQueueReceive(inferenceQueue, &receivedData, (TickType_t) 10) == pdPASS) {
            Serial.printf("[Core 0] >> Received: Class %d (Conf: %.2f)\n", 
                          receivedData.class_id, receivedData.confidence);

            if (receivedData.confidence > 0.75) { 
                char msg[100];
                sprintf(msg, "{\"id\":\"sentry_01\", \"class\":%d, \"conf\":%.2f}", 
                        receivedData.class_id, receivedData.confidence);
                
                // ลองส่ง (ถ้าต่อไม่ได้ก็แค่ fail เงียบๆ)
                if (client.connected()) {
                    client.publish(mqtt_topic, msg);
                    Serial.println(">> MQTT Published!");
                } else {
                    Serial.println(">> (Sim Mode) MQTT not connected, but Logic OK");
                }
            }
        }
        vTaskDelay(10 / portTICK_PERIOD_MS); 
    }
}

// ==========================================
// TASK 2: AI Inference (Core 1)
// ==========================================
void TaskAI(void *pvParameters) {
    Serial.printf("AI Task running on Core: %d\n", xPortGetCoreID());

    for (;;) {
        // จำลองการทำงาน AI
        float mock_confidence = (float)random(50, 100) / 100.0; 
        int mock_class = (mock_confidence > 0.8) ? 1 : 0;

        // จำลองเวลาประมวลผล (เช่น 200ms)
        vTaskDelay(200 / portTICK_PERIOD_MS); 

        InferenceResult resultToSend;
        resultToSend.confidence = mock_confidence;
        resultToSend.class_id = mock_class;
        resultToSend.timestamp = millis();

        // ส่งข้อมูลเข้า Queue
        xQueueSend(inferenceQueue, &resultToSend, 0);
        
        // Sampling rate
        vTaskDelay(100 / portTICK_PERIOD_MS); 
    }
}

// ==========================================
// MAIN SETUP
// ==========================================
void setup() {
    Serial.begin(115200);
    randomSeed(analogRead(0));

    inferenceQueue = xQueueCreate(10, sizeof(InferenceResult));

    // สร้าง Task
    xTaskCreatePinnedToCore(TaskAI,      "AI_Task",    8192,  NULL,  1,  NULL,  1);
    xTaskCreatePinnedToCore(TaskNetwork, "Net_Task",   4096,  NULL,  1,  NULL,  0);
}

void loop() {
    vTaskDelete(NULL); 
}