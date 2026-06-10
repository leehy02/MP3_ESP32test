#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLE2902.h>

// UUID (Android와 동일해야 함)
#define SERVICE_UUID        "e49a25f8-f69a-11e8-8eb2-f2801f1b9fd1"
#define WRITE_CHAR_UUID     "e49a25e0-f69a-11e8-8eb2-f2801f1b9fd1"   // 앱 → MCU
#define NOTIFY_CHAR_UUID    "e49a28e1-f69a-11e8-8eb2-f2801f1b9fd1"   // MCU → 앱

// 앱 → MCU 명령 프레임 정의
#define CMD_HEADER          0xEC
#define CMD_REQ_FILE_LIST   0xF1

BLEServer* pServer = nullptr;
BLEService* pService = nullptr;
BLECharacteristic* pWriteChar = nullptr;
BLECharacteristic* pNotifyChar = nullptr;

// 함수 미리 선언
void sendFileFrame(uint8_t fileNum, const char* name);
void sendDemoList();

// 체크섬 계산: ((Header + ID + Data) & 0xFF) XOR 0xFF
uint8_t calcChecksum(uint8_t header, uint8_t id, uint8_t data) {
  return (uint8_t)(((header + id + data) & 0xFF) ^ 0xFF);
}

class WriteCallback : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* pCharacteristic) override {
    String s = pCharacteristic->getValue();        // Arduino String
    size_t n = s.length();
    if (n == 0) return;

    // 1) 수신 바이트를 HEX로 출력
    Serial.printf("📥 Received (len=%u): ", (unsigned)n);
    for (size_t i = 0; i < n; ++i) {
      uint8_t b = (uint8_t)s[i];
      Serial.printf("%02X ", b);
    }
    Serial.println();

    // 2) 4바이트 프레임 파싱 [Header, ID, Data, Checksum]
    if (n == 4) {
      uint8_t header = (uint8_t)s[0];
      uint8_t id     = (uint8_t)s[1];
      uint8_t data   = (uint8_t)s[2];
      uint8_t cs_rx  = (uint8_t)s[3];

      uint8_t cs_calc = calcChecksum(header, id, data);

      if (cs_calc == cs_rx) {
        Serial.println("✔ checksum OK");
        Serial.printf("ℹ Header=%02X, ID=%02X, DATA=%02X\n", header, id, data);
      } else {
        Serial.printf("❌ checksum mismatch (calc=%02X, recv=%02X)\n", cs_calc, cs_rx);
      }
    }
  }
};

// DSP → APP : 0xF1, FileNum(1), FileName(32), Checksum(1) = 35바이트
void sendFileFrame(uint8_t fileNum, const char* name) {
  if (!pNotifyChar) {
    Serial.println("❌ pNotifyChar is null");
    return;
  }

  uint8_t frame[35];

  frame[0] = 0xF1;        // Header
  frame[1] = fileNum;     // File Number

  // FileName 32바이트 영역 초기화
  memset(&frame[2], 0, 32);

  // 이름 복사, 최대 32바이트
  size_t len = strlen(name);
  if (len > 32) len = 32;
  memcpy(&frame[2], name, len);

  // 임시 체크섬: 앞 34바이트 합의 하위 1바이트
  uint16_t sum = 0;
  for (int i = 0; i < 34; ++i) {
    sum += frame[i];
  }
  frame[34] = (uint8_t)(sum & 0xFF);

  // Notify 전송
  pNotifyChar->setValue(frame, 35);
  pNotifyChar->notify();

  // 디버그 출력
  Serial.print("📤 Notify FileFrame: ");
  for (int i = 0; i < 35; ++i) {
    Serial.printf("%02X ", frame[i]);
  }
  Serial.println();

  delay(50); // 연속 notify 안정화용
}

// 테스트용 파일 리스트 2개 전송
void sendDemoList() {
  sendFileFrame(0x01, "MUSIC01.MP3");
  sendFileFrame(0x02, "LIVE_TRACK.AAC");
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("Starting BLE server...");

  BLEDevice::init("ESP32_TestBLE");

  pServer = BLEDevice::createServer();
  pService = pServer->createService(SERVICE_UUID);

  // 앱 → MCU Write Characteristic
  pWriteChar = pService->createCharacteristic(
    WRITE_CHAR_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  pWriteChar->setCallbacks(new WriteCallback());

  // MCU → 앱 Notify Characteristic
  pNotifyChar = pService->createCharacteristic(
    NOTIFY_CHAR_UUID,
    BLECharacteristic::PROPERTY_NOTIFY
  );

  // Notify 활성화를 위한 CCCD descriptor
  pNotifyChar->addDescriptor(new BLE2902());

  pService->start();

  BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
  pAdvertising->addServiceUUID(SERVICE_UUID);
  pAdvertising->setScanResponse(true);

  BLEDevice::startAdvertising();

  Serial.println("✅ BLE Advertising 시작됨 (이름: ESP32_TestBLE)");
}

void loop() {
  delay(100);
}