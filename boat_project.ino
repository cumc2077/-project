#include <WiFi.h>
#include <ArduinoWebsockets.h>
#include <ArduinoJson.h>

const char* ssid = "VIETTEL_BINH";
const char* password = "12345678";
// CHÚ Ý: Chỉ dùng ws:// và IP, không thêm hậu tố phía sau
const char* ws_url = "ws://192.168.1.184:3000"; 

using namespace websockets;
WebsocketsClient client;

void onMessageCallback(WebsocketsMessage message) {
    // Tăng kích thước document lên một chút để chứa thêm key
    StaticJsonDocument<300> doc; 
    DeserializationError error = deserializeJson(doc, message.data());

    if (!error) {
        int lx = doc["lx"]; // -100 đến 100
        int ly = doc["ly"]; // -100 đến 100
        int l2 = doc["l2"]; // 0 đến 100
        int r2 = doc["r2"]; // 0 đến 100
        int btnX = doc["btnX"];

        // VÍ DỤ: Dùng R2 để điều khiển tốc độ động cơ (PWM)
        // ledcWrite(channel, map(r2, 0, 100, 0, 255));

        // In ra để debug
        Serial.printf("LX: %d | LY: %d | L2: %d | R2: %d\n", lx, ly, l2, r2);
    }
}

void setup() {
    Serial.begin(115200);
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
    Serial.println("\nWiFi Connected!");

    client.onMessage(onMessageCallback);
    
    // Thử kết nối
    bool connected = client.connect(ws_url);
    if(connected) {
        Serial.println("Kết nối Server THÀNH CÔNG!");
    } else {
        Serial.println("Kết nối THẤT BẠI!");
    }
}

void loop() {
    if(client.available()) {
        client.poll();
    } else {
        // Tự động kết nối lại nếu mất mạng
        client.connect(ws_url);
        delay(2000);
    }
}