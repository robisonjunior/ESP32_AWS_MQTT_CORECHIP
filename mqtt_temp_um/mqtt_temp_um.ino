#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_SHT31.h>
#include <PubSubClient.h>

// ================= CONFIGURAÇÕES WI-FI =================
const char* WIFI_SSID     = "DECO X50";
const char* WIFI_PASSWORD = "Aedws32rfgt#";

// ================= CONFIGURAÇÕES AWS MQTT =================
const char* MQTT_SERVER   = "54.158.240.197";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "admin_iot";
const char* MQTT_PASS     = "151805";
const char* MQTT_CLIENT   = "ESP32_SHT31_01";
const char* MQTT_TOPIC    = "sensores/esp32_01/telemetria";

// ================= CONFIGURAÇÕES DEEP SLEEP =================
#define TEMPO_SLEEP_MINUTOS 20
#define uS_PARA_FATOR_MIN   60000000ULL  // 60 segundos * 1.000.000 microssegundos

// Timeouts de segurança para não drenar a 18650 se o Wi-Fi ou Broker cair
const unsigned long TIMEOUT_WIFI_MS = 15000;
const unsigned long TIMEOUT_MQTT_MS = 10000;

Adafruit_SHT31 sht31 = Adafruit_SHT31();
WiFiClient espClient;
PubSubClient mqtt(espClient);

void entrarEmDeepSleep() {
  Serial.printf("Entrando em Deep Sleep por %d minutos...\n", TEMPO_SLEEP_MINUTOS);
  Serial.flush();

  mqtt.disconnect();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  esp_sleep_enable_timer_wakeup((uint64_t)TEMPO_SLEEP_MINUTOS * uS_PARA_FATOR_MIN);
  esp_deep_sleep_start();
}

bool conectarWiFi() {
  Serial.print("Conectando ao Wi-Fi: ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - inicio >= TIMEOUT_WIFI_MS) {
      Serial.println("\nTimeout no Wi-Fi! Abortando ciclo para economizar bateria.");
      return false;
    }
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
  return true;
}

bool conectarMQTT() {
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  unsigned long inicio = millis();

  while (!mqtt.connected()) {
    if (millis() - inicio >= TIMEOUT_MQTT_MS) {
      Serial.println("\nTimeout no Broker AWS! Abortando ciclo.");
      return false;
    }
    Serial.print("Conectando ao Broker AWS (54.158.240.197:1883)... ");
    if (mqtt.connect(MQTT_CLIENT, MQTT_USER, MQTT_PASS)) {
      Serial.println("CONECTADO!");
      return true;
    } else {
      Serial.printf("Falha (rc=%d). Tentando novamente...\n", mqtt.state());
      delay(1000);
    }
  }
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== CoreChip IoT | ESP32 + SHT31 (Deep Sleep 20 min -> AWS MQTT) ===");

  // Inicia I2C nos pinos padrão do ESP32 (SDA = GPIO 21, SCL = GPIO 22)
  Wire.begin(21, 22);

  if (!sht31.begin(0x44)) {
    Serial.println("ERRO: Sensor SHT31 nao encontrado no endereco 0x44!");
    entrarEmDeepSleep();
  }

  float temp = sht31.readTemperature();
  float hum  = sht31.readHumidity();

  if (isnan(temp) || isnan(hum)) {
    Serial.println("ERRO: Falha na leitura do SHT31!");
    entrarEmDeepSleep();
  }

  if (conectarWiFi() && conectarMQTT()) {
    char payload[96];
    snprintf(payload, sizeof(payload), "{\"temperatura\": %.2f, \"umidade\": %.2f}", temp, hum);

    Serial.printf("Publicando em %s -> %s\n", MQTT_TOPIC, payload);

    if (mqtt.publish(MQTT_TOPIC, payload)) {
      // Garante que o buffer TCP/MQTT transmita o pacote antes de desligar o rádio
      mqtt.loop();
      delay(250);
      Serial.println("Pacote entregue com sucesso na AWS!");
    } else {
      Serial.println("Falha ao publicar pacote MQTT.");
    }
  }

  // Dorme imediatamente após o envio (ou em caso de falha de rede)
  entrarEmDeepSleep();
}

void loop() {
  // Não utilizado: o ESP32 reinicia pelo setup() a cada despertar do Deep Sleep
}