#include <WiFi.h>
#include <ArduinoWebsockets.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h> // Bắt buộc cài đặt thư viện ESP32Servo

// --- CẤU HÌNH WIFI & IP SERVER ---
const char* ssid = "BOAT";
const char* password = "12345678";
const char* ws_url = "ws://your.ip";

// --- CẤU HÌNH CHÂN CHÓ ESP32 ---
const int ESC_PIN = 12;   // Chân tín hiệu nối vào ESC (Motor chính)
const int SERVO_PIN = 13; // Chân tín hiệu nối vào Servo (Bánh lái)

// Khởi tạo đối tượng Servo
Servo esc;
Servo rudder;

unsigned long lastMsg = 0;
int lx = 0; // Bẻ lái (-100 đến +100)
int l2 = 0; // Lùi (0-100)
int r2 = 0; // Tiến (0-100)

using namespace websockets;
WebsocketsClient client;

void onMessageCallback(WebsocketsMessage message) {
    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, message.data());
    
    if (error) {
        Serial.print("JSON parse error: ");
        Serial.println(error.c_str());
        return;
    }

    lastMsg = millis();
    
    // Lấy tất cả giá trị điều khiển
    lx = doc["lx"] | 0; // Bẻ lái, mặc định 0
    l2 = doc["l2"] | 0; // Lùi, mặc định 0
    r2 = doc["r2"] | 0; // Tiến, mặc định 0

    Serial.printf("Received - LX:%d L2:%d R2:%d\n", lx, l2, r2);
}

void executeControl() {
    // Failsafe: Nếu mất kết nối > 0.5s thì dừng tàu và trả lái về giữa
    if (millis() - lastMsg > 500) {
        esc.writeMicroseconds(1500);    // 1500us là tín hiệu DỪNG cho ESC
        rudder.writeMicroseconds(1500); // 1500us là góc GIỮA (90 độ) cho Servo
        return;
    }

    // --- XỬ LÝ ĐỘNG CƠ CHÍNH (ESC) ---
    int escValue = 1500; // Mặc định là dừng
    
    // Ưu tiên R2 (Tiến), nếu không bấm R2 thì mới xét L2 (Lùi)
    if (r2 > 5) { // Ngưỡng chống nhiễu nhẹ (5%)
        // Map tín hiệu Tiến (0-100) sang dải xung (1500-2000us)
        escValue = map(r2, 0, 100, 1500, 2000); 
    } else if (l2 > 5) {
        // Map tín hiệu Lùi (0-100) sang dải xung (1500-1000us)
        escValue = map(l2, 0, 100, 1500, 1000); 
    }
    esc.writeMicroseconds(escValue);

    // --- XỬ LÝ BÁNH LÁI (SERVO) ---
    // Map tín hiệu bẻ lái (-100 đến 100) sang dải xung Servo (1000-2000us)
    // Nếu bạn muốn đảo chiều bẻ lái, đổi chỗ 1000 và 2000 ở hàm map dưới đây.
    int servoValue = map(lx, -100, 100, 1000, 2000);
    rudder.writeMicroseconds(servoValue);
}

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== BOAT CONTROL SYSTEM (ESC & SERVO) ===");

    // --- CẤU HÌNH ESP32 SERVO ---
    // Phân bổ timer cho PWM (bắt buộc cho ESP32)
    ESP32PWM::allocateTimer(0);
    ESP32PWM::allocateTimer(1);
    ESP32PWM::allocateTimer(2);
    ESP32PWM::allocateTimer(3);
    
    // Đặt tần số 50Hz chuẩn cho ESC và Servo RC
    esc.setPeriodHertz(50);
    rudder.setPeriodHertz(50);
    
    // Đính kèm chân và thiết lập giới hạn vi giây (1000us - 2000us)
    esc.attach(ESC_PIN, 1000, 2000);
    rudder.attach(SERVO_PIN, 1000, 2000);

    // Setup ban đầu: Gửi tín hiệu 1500us để "Arm" (khởi động) ESC và giữ thẳng lái
    esc.writeMicroseconds(1500);
    rudder.writeMicroseconds(1500);
    delay(2000); // Đợi ESC nhận tín hiệu khởi động

    // --- KẾT NỐI WIFI ---
    Serial.print("Connecting to WiFi");
    WiFi.begin(ssid, password);
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 30) {
        delay(500);
        Serial.print(".");
        attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\n✅ WiFi Connected!");
        Serial.print("IP Address: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("\n❌ WiFi Connection Failed!");
    }

    // --- KẾT NỐI WEBSOCKET ---
    client.onMessage(onMessageCallback);
    
    if (client.connect(ws_url)) {
        Serial.println("✅ WebSocket Connected!");
    } else {
        Serial.println("❌ WebSocket Connection Failed!");
    }
}

void loop() {
    // Kiểm tra kết nối WiFi
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("⚠️ WiFi disconnected! Attempting reconnect...");
        // Failsafe ngắt động cơ khi rớt WiFi
        esc.writeMicroseconds(1500); 
        WiFi.reconnect();
        delay(1000);
        return;
    }

    // Xử lý WebSocket
    if (client.available()) {
        client.poll();
    } else {
        // Thử kết nối lại WebSocket mỗi 2 giây
        static unsigned long lastRetry = 0;
        if (millis() - lastRetry > 2000) {
            Serial.println("⚠️ WebSocket disconnected! Reconnecting...");
            if (client.connect(ws_url)) {
                Serial.println("✅ WebSocket reconnected!");
            }
            lastRetry = millis();
        }
    }
    
    executeControl();
    
    // Nhỏ delay để tránh CPU quá tải
    delay(10);
}
