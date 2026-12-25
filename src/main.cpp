#include <Arduino.h>
#include <cstdint>
#include <SPI.h>
#include <MFRC522.h>
#include <Adafruit_NeoPixel.h>

// ================= ПИНЫ ESP32-C6 =================
// Шина RS485
#define RS485_TX_PIN    16
#define RS485_RX_PIN    17
#define RS485_DIR_PIN   0

// RFID RC-522 (SPI)
#define SPI_MOSI_PIN    5
#define SPI_MISO_PIN    19
#define SPI_SCK_PIN     6
#define RFID_CS_PIN     7
//использ программный сброс
#define RFID_RST_PIN    MFRC522::UNUSED_PIN

// Датчики и периферия
#define HALL_SENSOR_PIN 3
#define HCSR04_TRIG_PIN 18
#define HCSR04_ECHO_PIN 1

// Исполнительные устройства
#define SOLENOID_PIN    14
#define BUZZER_PIN      2
#define ARGB_PIN        8
#define OPEN_BTN_PIN    20

// ================= НАСТРОЙКИ ПЕРИФЕРИИ =================
#define NUM_LEDS 24
Adafruit_NeoPixel strip(NUM_LEDS, ARGB_PIN, NEO_GRB + NEO_KHZ800);
MFRC522 rfid(RFID_CS_PIN, RFID_RST_PIN);

// ================= БИНАРНЫЙ ПРОТОКОЛ =================
#pragma pack(push, 1)
struct FrameRS485 {
    uint8_t  start_byte;
    uint8_t  device_id;
    uint8_t  command;
    uint16_t data_length;
    uint8_t  event_hash[32];
    uint8_t  payload[64];
    uint16_t crc16;
};
#pragma pack(pop)

enum Commands {
    CMD_POLL               = 0x00,
    CMD_FACE_TRIG          = 0x01,
    CMD_OPEN_GATE          = 0x02,
    CMD_BLOCK_GATE         = 0x03,
    CMD_PASS_SUCCESS       = 0x04,
    CMD_PASS_NOT_COMPLETED = 0x05,
    CMD_RFID_READ          = 0x06,
    CMD_DB_UPDATE          = 0x07,
    CMD_NO_EVENTS          = 0xFE
};

// Структура исходящего события для потокобезопасной очереди
struct TxEvent {
    uint8_t  command;
    uint16_t payload_len;
    uint8_t  payload[64];
};

// ================= FreeRTOS & КОНЕЧНЫЙ АВТОМАТ =================
enum GateState {
    STATE_IDLE,
    STATE_SCANNING_COOLDOWN,
    STATE_AUTHORIZED,
    STATE_PASSING,
    STATE_CLOSING,
    STATE_BLOCKED
};

volatile GateState currentState = STATE_IDLE;
volatile bool hall_triggered = false;

uint8_t current_event_hash[32] = {0};

unsigned long state_timer = 0;
const unsigned long PASS_TIMEOUT = 2000;

QueueHandle_t uartQueue;     // Входящие команды от мастера -> Task_Hardware
QueueHandle_t txEventQueue;  // Исходящие события (Hardware / RFID) -> Task_RS485

// Переменные для кнопки и логики ручного открытия
unsigned long btnPressTime = 0;
bool btnPressed = false;
bool btnLongPressHandled = false;
bool is_manual_open = false;

// ================= ПРЕРЫВАНИЕ ДАТЧИКА ХОЛЛА =================
void IRAM_ATTR isr_hall() {
    hall_triggered = true;
}

// ================= ХЕЛПЕР ОЧЕРЕДИ СОБЫТИЙ =================
bool enqueueTxEvent(uint8_t cmd, const uint8_t* payload = nullptr, uint16_t len = 0) {
    TxEvent ev = {};
    ev.command = cmd;
    if (payload != nullptr && len > 0) {
        ev.payload_len = (len <= sizeof(ev.payload)) ? len : sizeof(ev.payload);
        memcpy(ev.payload, payload, ev.payload_len);
    }

    return xQueueSend(txEventQueue, &ev, 0) == pdTRUE;
}

// ================= РАБОТА С RS485 =================
uint16_t calculateCRC16(const uint8_t *data, size_t length) {
    uint16_t crc = 0xFFFF;
    for (size_t pos = 0; pos < length; pos++) {
        crc ^= (uint16_t)data[pos];
        for (int i = 8; i != 0; i--) {
            if ((crc & 0x0001) != 0) {
                crc >>= 1;
                crc ^= 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

void sendRS485Frame(uint8_t cmd, const uint8_t* hash = nullptr, const uint8_t* payload = nullptr, uint16_t payload_len = 0) {
    FrameRS485 frame = {0};
    frame.start_byte = 0xAA;
    frame.device_id = 0x01;
    frame.command = cmd;
    frame.data_length = payload_len;

    if (hash != nullptr) memcpy(frame.event_hash, hash, 32);
    if (payload != nullptr && payload_len <= 64) memcpy(frame.payload, payload, payload_len);

    frame.crc16 = calculateCRC16((uint8_t*)&frame, sizeof(FrameRS485) - 2);

    digitalWrite(RS485_DIR_PIN, HIGH);
    Serial1.write((uint8_t*)&frame, sizeof(FrameRS485));
    Serial1.flush();
    digitalWrite(RS485_DIR_PIN, LOW);
}

// ================= ЗАДАЧИ FREERTOS =================

void Task_RS485(void *pvParameters) {
    uint8_t buffer[sizeof(FrameRS485)];
    size_t index = 0;

    for (;;) {
        while (Serial1.available() > 0) {
            uint8_t b = Serial1.read();

            if (index == 0 && b != 0xAA) continue;

            buffer[index++] = b;

            if (index == sizeof(FrameRS485)) {
                FrameRS485* receivedFrame = (FrameRS485*)buffer;
                uint16_t expectedCRC = calculateCRC16(buffer, sizeof(FrameRS485) - 2);

                if (receivedFrame->crc16 == expectedCRC) {
                    if (receivedFrame->device_id == 0x01 || receivedFrame->device_id == 0xFF) {

                        // ОБРАБОТКА ПОЛЛИНГА (ОПРОСА)
                        if (receivedFrame->command == CMD_POLL) {
                            TxEvent ev;
                            if (xQueueReceive(txEventQueue, &ev, 0) == pdTRUE) {
                                // Отдаем следующее событие из FIFO-очереди (вместе с payload, если он есть)
                                sendRS485Frame(ev.command, current_event_hash, ev.payload, ev.payload_len);
                            } else {
                                sendRS485Frame(CMD_NO_EVENTS, current_event_hash);
                            }
                        }
                        // ОБРАБОТКА ИСПОЛНИТЕЛЬНЫХ КОМАНД
                        else {
                            xQueueSend(uartQueue, &receivedFrame->command, portMAX_DELAY);

                            if (receivedFrame->command == CMD_OPEN_GATE || receivedFrame->command == CMD_BLOCK_GATE) {
                                memcpy(current_event_hash, receivedFrame->event_hash, 32);
                                sendRS485Frame(receivedFrame->command, receivedFrame->event_hash);
                            }
                        }
                    }
                }
                index = 0;
            }
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}

float getDistance() {
    digitalWrite(HCSR04_TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(HCSR04_TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(HCSR04_TRIG_PIN, LOW);

    long duration = pulseIn(HCSR04_ECHO_PIN, HIGH, 11600);
    if (duration == 0) return 999.0;
    return duration * 0.034 / 2;
}

void Task_Hardware(void *pvParameters) {
    uint8_t rxCommand;
    float start_distance = 0;

    for (;;) {
        // ОБРАБОТКА ФИЗИЧЕСКОЙ КНОПКИ
        if (digitalRead(OPEN_BTN_PIN) == LOW) {
            if (!btnPressed) {
                btnPressed = true;
                btnPressTime = millis();
                btnLongPressHandled = false;
            } else {
                if ((millis() - btnPressTime > 1500) && !btnLongPressHandled) {
                    btnLongPressHandled = true;
                    is_manual_open = true;
                    digitalWrite(SOLENOID_PIN, HIGH);
                    hall_triggered = false;
                    state_timer = millis();
                    currentState = STATE_AUTHORIZED;
                }
            }
        } else {
            if (btnPressed) {
                unsigned long pressDuration = millis() - btnPressTime;
                if (pressDuration > 80 && pressDuration < 1500 && !btnLongPressHandled) {
                    digitalWrite(SOLENOID_PIN, LOW);
                    currentState = STATE_BLOCKED;
                    state_timer = millis();
                }
                btnPressed = false;
            }
        }

        // ГЛОБАЛЬНАЯ ОБРАБОТКА КОМАНД ОТ СЕРВЕРА
        if (xQueueReceive(uartQueue, &rxCommand, 0) == pdTRUE) {
            if (rxCommand == CMD_OPEN_GATE) {
                if (currentState == STATE_IDLE || currentState == STATE_BLOCKED) {
                    is_manual_open = true;
                } else {
                    is_manual_open = false;
                }

                digitalWrite(SOLENOID_PIN, HIGH);
                hall_triggered = false;

                float current_dist = getDistance();
                start_distance = (current_dist < 900.0) ? current_dist : 70.0;

                state_timer = millis();
                currentState = STATE_AUTHORIZED;

            } else if (rxCommand == CMD_BLOCK_GATE) {
                digitalWrite(SOLENOID_PIN, LOW);
                currentState = STATE_BLOCKED;
                state_timer = millis();
            }
        }

        // КОНЕЧНЫЙ АВТОМАТ
        switch (currentState) {
            case STATE_IDLE:
                if (getDistance() < 70.0) {
                    enqueueTxEvent(CMD_FACE_TRIG);
                    currentState = STATE_SCANNING_COOLDOWN;
                    state_timer = millis();
                }
                break;

            case STATE_SCANNING_COOLDOWN:
                if (millis() - state_timer > 5000) currentState = STATE_IDLE;
                break;

            case STATE_AUTHORIZED:
                if (hall_triggered || digitalRead(HALL_SENSOR_PIN) == LOW) {
                    digitalWrite(SOLENOID_PIN, LOW);
                    hall_triggered = false;
                    if (!is_manual_open) {
                        enqueueTxEvent(CMD_PASS_SUCCESS);
                    }
                    currentState = STATE_CLOSING;
                } else {
                    float dist = getDistance();

                    if (!is_manual_open && dist > start_distance + 50.0 && dist < 900.0) {
                        currentState = STATE_CLOSING;
                        enqueueTxEvent(CMD_PASS_NOT_COMPLETED);
                    } else if (millis() - state_timer > PASS_TIMEOUT) {
                        currentState = STATE_CLOSING;
                        if (!is_manual_open) {
                            enqueueTxEvent(CMD_PASS_NOT_COMPLETED);
                        }
                    }
                }
                break;

            case STATE_PASSING:
                if (digitalRead(HALL_SENSOR_PIN) == HIGH) {
                    currentState = STATE_CLOSING;
                    if (!is_manual_open) {
                        enqueueTxEvent(CMD_PASS_SUCCESS);
                    }
                }
                break;

            case STATE_CLOSING:
                digitalWrite(SOLENOID_PIN, LOW);
                vTaskDelay(500 / portTICK_PERIOD_MS);
                currentState = STATE_IDLE;
                break;

            case STATE_BLOCKED:
                if (millis() - state_timer > 2000) currentState = STATE_IDLE;
                break;
        }
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

void Task_LED(void *pvParameters) {
    float green_level = 0;

    for (;;) {
        float breath = (sin(millis() / 400.0) + 1.0) / 2.0;
        uint8_t blue_bright = 25 + (breath * 230);

        switch (currentState) {
            case STATE_IDLE:
                if (green_level > 0) {
                    green_level -= 1.5;
                    if (green_level < 0) green_level = 0;
                }
                for (int i = 0; i < NUM_LEDS; i++) {
                    if (i < (int)green_level) strip.setPixelColor(i, strip.Color(0, 255, 0));
                    else strip.setPixelColor(i, strip.Color(0, 0, blue_bright));
                }
                break;

            case STATE_SCANNING_COOLDOWN: {
                if (green_level > 0) {
                    green_level -= 1.5;
                    if (green_level < 0) green_level = 0;
                }
                int pos = (millis() / 50) % (NUM_LEDS * 2);
                int actual_pos = pos < NUM_LEDS ? pos : (NUM_LEDS * 2 - 1 - pos);

                for (int i = 0; i < NUM_LEDS; i++) {
                    if (i < (int)green_level) {
                        strip.setPixelColor(i, strip.Color(0, 255, 0));
                    } else if (i == actual_pos) {
                        strip.setPixelColor(i, strip.Color(255, 255, 0));
                    } else {
                        strip.setPixelColor(i, strip.Color(0, 0, blue_bright / 2));
                    }
                }
                break;
            }

            case STATE_AUTHORIZED:
            case STATE_PASSING: {
                unsigned long elapsed = millis() - state_timer;
                if (elapsed < 500) {
                    green_level = (elapsed * (float)NUM_LEDS) / 500.0;
                } else if (elapsed <= PASS_TIMEOUT) {
                    green_level = NUM_LEDS - ((elapsed - 500.0) * NUM_LEDS) / (PASS_TIMEOUT - 500.0);
                } else {
                    green_level = 0;
                }

                for (int i = 0; i < NUM_LEDS; i++) {
                    if (i < (int)green_level) strip.setPixelColor(i, strip.Color(0, 255, 0));
                    else strip.setPixelColor(i, strip.Color(0, 0, blue_bright));
                }
                break;
            }

            case STATE_CLOSING:
                green_level -= 2.0;
                if (green_level < 0) green_level = 0;
                for (int i = 0; i < NUM_LEDS; i++) {
                    if (i < (int)green_level) strip.setPixelColor(i, strip.Color(0, 255, 0));
                    else strip.setPixelColor(i, strip.Color(0, 0, blue_bright));
                }
                break;

            case STATE_BLOCKED:
                green_level = 0;
                if ((millis() / 200) % 2 == 0) {
                    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, strip.Color(255, 0, 0));
                } else {
                    strip.clear();
                }
                break;
        }
        strip.show();
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

// ================= ЗАДАЧА RFID RC-522 =================
void Task_RFID(void *pvParameters) {
    uint8_t last_uid[10] = {0};
    uint8_t last_uid_size = 0;
    unsigned long last_read_time = 0;
    unsigned long last_health_check = 0;

    const unsigned long RFID_COOLDOWN_MS = 2500;
    const unsigned long HEALTH_CHECK_INTERVAL = 10000;

    for (;;) {
        unsigned long now = millis();
        GateState stateSnapshot = currentState;

        if (stateSnapshot == STATE_IDLE && (now - last_health_check > HEALTH_CHECK_INTERVAL)) {
            last_health_check = now;
            byte ver = rfid.PCD_ReadRegister(rfid.VersionReg);
            if (ver == 0x00 || ver == 0xFF) {
                rfid.PCD_Init();
            }
        }

        if (stateSnapshot == STATE_IDLE || stateSnapshot == STATE_SCANNING_COOLDOWN) {
            if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
                bool isSameCard = (rfid.uid.size == last_uid_size) &&
                                  (memcmp(rfid.uid.uidByte, last_uid, last_uid_size) == 0);

                if (!isSameCard || (now - last_read_time > RFID_COOLDOWN_MS)) {

                    last_uid_size = (rfid.uid.size <= sizeof(last_uid)) ? rfid.uid.size : sizeof(last_uid);
                    memcpy(last_uid, rfid.uid.uidByte, last_uid_size);
                    last_read_time = now;

                    enqueueTxEvent(CMD_RFID_READ, rfid.uid.uidByte, last_uid_size);

                    if (currentState == STATE_IDLE) {
                        currentState = STATE_SCANNING_COOLDOWN;
                        state_timer = millis();
                    }

                    digitalWrite(BUZZER_PIN, HIGH);
                    vTaskDelay(60 / portTICK_PERIOD_MS);
                    digitalWrite(BUZZER_PIN, LOW);
                }

                rfid.PICC_HaltA();
                rfid.PCD_StopCrypto1();
            }
        }

        vTaskDelay(50 / portTICK_PERIOD_MS);
    }
}

void playStartupEffect() {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(150);
    digitalWrite(BUZZER_PIN, LOW);

    uint32_t colors[3] = {strip.Color(255, 0, 0), strip.Color(0, 255, 0), strip.Color(0, 0, 255)};

    for (int c = 0; c < 3; c++) {
        strip.clear();
        for (int i = 0; i < NUM_LEDS; i++) {
            strip.setPixelColor(i, colors[c]);
            strip.show();
            delay(15);
        }
    }
}

// ================= ИНИЦИАЛИЗАЦИЯ =================
void setup() {
    pinMode(RS485_DIR_PIN, OUTPUT);
    digitalWrite(RS485_DIR_PIN, LOW);

    pinMode(SOLENOID_PIN, OUTPUT);
    digitalWrite(SOLENOID_PIN, LOW);

    pinMode(HCSR04_TRIG_PIN, OUTPUT);
    pinMode(HCSR04_ECHO_PIN, INPUT);

    pinMode(OPEN_BTN_PIN, INPUT_PULLUP);
    pinMode(BUZZER_PIN, OUTPUT);

    pinMode(HALL_SENSOR_PIN, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(HALL_SENSOR_PIN), isr_hall, FALLING);

    SPI.begin(SPI_SCK_PIN, SPI_MISO_PIN, SPI_MOSI_PIN, RFID_CS_PIN);
    rfid.PCD_Init();

    strip.begin();
    strip.show();
    strip.setBrightness(255);
    playStartupEffect();

    Serial1.setRxBufferSize(8192);
    Serial1.begin(230400, SERIAL_8N1, RS485_RX_PIN, RS485_TX_PIN);

    uartQueue = xQueueCreate(5, sizeof(uint8_t));
    txEventQueue = xQueueCreate(10, sizeof(TxEvent));

    xTaskCreate(Task_RS485, "RS485_Task", 4096, NULL, 3, NULL);
    xTaskCreate(Task_Hardware, "HW_Task", 4096, NULL, 2, NULL);
    xTaskCreate(Task_LED, "LED_Task", 4096, NULL, 2, NULL);
    xTaskCreate(Task_RFID, "RFID_Task", 4096, NULL, 1, NULL);
}

void loop() {
    vTaskDelete(NULL);
}