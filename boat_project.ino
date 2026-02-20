#include <WiFi.h>
#include <ArduinoWebsockets.h>
#include <ArduinoJson.h>

// --- CẤU HÌNH WIFI & IP SERVER ---
const char* ssid = "BOAT";
const char* password = "12345678";
const char* ws_url = "ws://your.ip";

// Chân DRV8871
const int L_IN1 = 12; const int L_IN2 = 13;
const int R_IN1 = 26; const int R_IN2 = 27;

// PWM Configuration for ESP32
const int PWM_FREQ = 5000;
const int PWM_RESOLUTION = 8;

unsigned long lastMsg = 0;
int lx = 0; // Bẻ lái (-100 đến +100)
int l2 = 0; // Lùi (0-100)
int r2 = 0; // Tiến (0-100)

using namespace websockets;
WebsocketsClient client;

// Hàm điều khiển motor với steering
void drive(int speed, int steering, bool forward, bool backward) {
    if (speed == 0 && !forward && !backward) {
        // Dừng hẳn
        ledcWrite(L_IN1, 0);
        ledcWrite(L_IN2, 0);
        ledcWrite(R_IN1, 0);
        ledcWrite(R_IN2, 0);
        return;
    }

    // Tính toán tốc độ cho mỗi bánh dựa trên steering
    // steering: -100 (rẽ trái max) đến +100 (rẽ phải max)
    int leftSpeed = speed;
    int rightSpeed = speed;

    if (steering < 0) {
        // Rẽ trái: giảm tốc bánh trái
        leftSpeed = speed * (100 + steering) / 100;
    } else if (steering > 0) {
        // Rẽ phải: giảm tốc bánh phải
        rightSpeed = speed * (100 - steering) / 100;
    }

    // Đảm bảo giá trị trong khoảng 0-255
    leftSpeed = constrain(leftSpeed, 0, 255);
    rightSpeed = constrain(rightSpeed, 0, 255);

    if (forward) {
        // Tiến
        ledcWrite(L_IN1, leftSpeed);
        ledcWrite(L_IN2, 0);
        ledcWrite(R_IN1, rightSpeed);
        ledcWrite(R_IN2, 0);
    } else if (backward) {
        // Lùi
        ledcWrite(L_IN1, 0);
        ledcWrite(L_IN2, leftSpeed);
        ledcWrite(R_IN1, 0);
        ledcWrite(R_IN2, rightSpeed);
    }
}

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
    // Failsafe: Nếu mất kết nối > 0.5s thì dừng xe
    if (millis() - lastMsg > 500) {
        drive(0, 0, false, false);
        return;
    }

    int speed = 0;
    bool forward = false;
    bool backward = false;

    // Ưu tiên R2 (Tiến), nếu không bấm R2 thì mới xét L2 (Lùi)
    if (r2 > 5) { // Ngưỡng chống nhiễu nhẹ (5%)
        speed = map(r2, 0, 100, 0, 255);
        forward = true;
    } else if (l2 > 5) {
        speed = map(l2, 0, 100, 0, 255);
        backward = true;
    }

    drive(speed, lx, forward, backward);
}

void setupPWM() {
    // Cấu hình PWM cho ESP32 (Core 3.x API)
    // ledcAttach(pin, freq, resolution) returns channel number
    ledcAttach(L_IN1, PWM_FREQ, PWM_RESOLUTION);
    ledcAttach(L_IN2, PWM_FREQ, PWM_RESOLUTION);
    ledcAttach(R_IN1, PWM_FREQ, PWM_RESOLUTION);
    ledcAttach(R_IN2, PWM_FREQ, PWM_RESOLUTION);

    Serial.println("PWM channels configured!");
}

void setup() {
    Serial.begin(115200);
    Serial.println("\n=== BOAT CONTROL SYSTEM ===");

    // Cấu hình PWM
    setupPWM();

    // Dừng motor ban đầu
    drive(0, 0, false, false);

    // Kết nối WiFi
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

    // Kết nối WebSocket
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
