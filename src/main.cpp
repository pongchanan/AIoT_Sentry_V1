#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

// ==========================================
// CONFIGURATION (แก้ไขตรงนี้)
// ==========================================
const char* ssid = "YOUR_WIFI_SSID";          // ชื่อ WiFi
const char* password = "YOUR_WIFI_PASSWORD";  // รหัส WiFi
const char* mqtt_server = "192.168.1.XX";     // IP ของ Proxmox / MQTT Broker
const int mqtt_port = 1883;
const char* mqtt_topic = "sentry/detection";  // Topic ที่จะส่งข้อมูลไป

// --- ส่วนของ Model AI (Uncomment เมื่อมีไฟล์ model.h) ---
// #include "model.h"

// ==========================================
// GLOBALS & OBJECTS
// ==========================================
WiFiClient espClient;
PubSubClient client(espClient);

// สร้างท่อสำหรับส่งข้อมูลระหว่าง Core
QueueHandle_t inferenceQueue;

// โครงสร้างข้อมูลที่จะส่งใน Queue
struct InferenceResult {
    float confidence;
    int class_id;
    unsigned long timestamp;
};

// ==========================================
// HELPER FUNCTIONS (Network)
// ==========================================
void setup_wifi() {
    delay(10);
    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ssid);

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("");
    Serial.println("WiFi connected");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
}

void reconnect() {
    // Loop จนกว่าจะต่อ MQTT ได้
    while (!client.connected()) {
        Serial.print("Attempting MQTT connection...");
        // สร้าง Client ID แบบสุ่ม (หรือ fix ชื่อก็ได้)
        String clientId = "ESP32SentryClient-";
        clientId += String(random(0xffff), HEX);
        
        if (client.connect(clientId.c_str())) {
            Serial.println("connected");
            // ถ้าอยาก Subscribe topic อะไรให้ใส่ตรงนี้
            // client.subscribe("sentry/command"); 
        } else {
            Serial.print("failed, rc=");
            Serial.print(client.state());
            Serial.println(" try again in 5 seconds");
            // รอ 5 วิแล้วลองใหม่ (ใช้ vTaskDelay เพื่อไม่ให้ Block Task อื่นถาวร)
            vTaskDelay(5000 / portTICK_PERIOD_MS);
        }
    }
}

// ==========================================
// TASK 1: Networking (Core 0)
// หน้าที่: จัดการ WiFi/MQTT และส่งข้อมูลออก
// ==========================================
void TaskNetwork(void *pvParameters) {
    Serial.print("Network Task running on Core: ");
    Serial.println(xPortGetCoreID());

    // 1. Setup Network
    setup_wifi();
    client.setServer(mqtt_server, mqtt_port);

    InferenceResult receivedData;

    for (;;) { // Infinite Loop
        // เช็ค WiFi
        if (WiFi.status() != WL_CONNECTED) {
            setup_wifi();
        }

        // เช็ค MQTT
        if (!client.connected()) {
            reconnect();
        }
        client.loop(); // รักษา Connection MQTT

        // 2. รอรับข้อมูลจาก Queue (รอได้สูงสุด 10 tick)
        if (xQueueReceive(inferenceQueue, &receivedData, (TickType_t) 10) == pdPASS) {
            
            // Log ดูใน Serial Monitor
            Serial.printf("[Core 0] Received from Queue: Class %d, Conf: %.2f\n", 
                          receivedData.class_id, receivedData.confidence);

            // 3. กรองค่าความมั่นใจ (Threshold)
            if (receivedData.confidence > 0.75) { 
                Serial.println(">> Action: Sending MQTT...");
                
                // สร้าง JSON payload
                char msg[100];
                sprintf(msg, "{\"id\": \"sentry_01\", \"class\": %d, \"conf\": %.2f, \"ts\": %lu}", 
                        receivedData.class_id, receivedData.confidence, receivedData.timestamp);
                
                // ส่งข้อมูลจริง!
                if (client.publish(mqtt_topic, msg)) {
                    Serial.println(">> MQTT Sent Successfully");
                } else {
                    Serial.println(">> MQTT Send Failed");
                }
            }
        }

        // พัก Task นิดหน่อย (10ms) เพื่อให้ Watchdog ทำงานได้
        vTaskDelay(10 / portTICK_PERIOD_MS); 
    }
}

// ==========================================
// TASK 2: AI Inference (Core 1)
// หน้าที่: รัน AI / อ่าน Sensor (ห้ามมี Delay ยาวๆ)
// ==========================================
void TaskAI(void *pvParameters) {
    Serial.print("AI Task running on Core: ");
    Serial.println(xPortGetCoreID());

    // --- ส่วน Setup AI (Uncomment เมื่อมีของ) ---
    // if (!inference.begin()) { Serial.println("Failed to start inference"); }

    for (;;) {
        unsigned long start_time = millis();

        // ------------------------------------------------
        // 1. ส่วนนี้คือการจำลองผลลัพธ์ (MOCK DATA)
        // (เมื่อ Hardware มาถึง ให้ลบส่วนนี้ แล้วใส่ Code อ่าน Sensor จริง)
        // ------------------------------------------------
        
        // สุ่มค่าความมั่นใจ 0.00 - 1.00
        float mock_confidence = (float)random(50, 100) / 100.0; 
        int mock_class = (mock_confidence > 0.8) ? 1 : 0; // สมมติว่าถ้ามั่นใจมากคือเจอ (Class 1)

        // จำลองเวลาประมวลผลของ AI (ปกติใช้เวลาประมาณ 100-300ms)
        vTaskDelay(200 / portTICK_PERIOD_MS); 

        // ------------------------------------------------
        // 2. ส่งผลลัพธ์เข้า Queue
        // ------------------------------------------------
        InferenceResult resultToSend;
        resultToSend.confidence = mock_confidence;
        resultToSend.class_id = mock_class;
        resultToSend.timestamp = millis();

        // ส่งเข้าท่อ (Wait time = 0 คือถ้าท่อเต็มก็ทิ้งเลย ไม่รอ)
        xQueueSend(inferenceQueue, &resultToSend, 0);

        // ควบคุม Sampling Rate (เช่น ตรวจจับทุกๆ 500ms)
        // vTaskDelayUntil จะแม่นยำกว่า vTaskDelay ธรรมดาแต่นี่ยากไป เอาแบบนี้ก่อน
        vTaskDelay(100 / portTICK_PERIOD_MS); 
    }
}

// ==========================================
// MAIN SETUP
// ==========================================
void setup() {
    Serial.begin(115200);
    
    // สุ่ม Seed สำหรับ Mock Data
    randomSeed(analogRead(0));

    // 1. สร้าง Queue (เก็บได้ 10 รายการ)
    inferenceQueue = xQueueCreate(10, sizeof(InferenceResult));
    if (inferenceQueue == NULL) Serial.println("Error creating the queue");

    Serial.println("Starting Dual-Core System...");

    // 2. สร้าง Task AI (Core 1 - High Priority)
    xTaskCreatePinnedToCore(
        TaskAI,      "AI_Task",    8192,  NULL,  1,  NULL,  1 
    );

    // 3. สร้าง Task Network (Core 0 - Low Priority but handles comms)
    xTaskCreatePinnedToCore(
        TaskNetwork, "Net_Task",   4096,  NULL,  1,  NULL,  0
    );
}

void loop() {
    // ลบ Loop Task ทิ้งไปเลย เพราะเราใช้ FreeRTOS Tasks แล้ว
    vTaskDelete(NULL); 
}