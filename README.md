# CoreChip IoT — Nó Sensor ESP32 + SHT31 via MQTT na AWS EC2

![Platform](https://img.shields.io/badge/Platform-ESP32--WROOM--32-00979D?style=flat-square&logo=espressif&logoColor=white)
![Sensor](https://img.shields.io/badge/Sensor-Sensirion%20SHT31%20(I2C)-blue?style=flat-square)
![Protocol](https://img.shields.io/badge/Protocol-MQTT%20v3.1.1-660066?style=flat-square&logo=mqtt&logoColor=white)
![Cloud](https://img.shields.io/badge/Cloud-AWS%20EC2%20%7C%20Mosquitto-FF9900?style=flat-square&logo=amazonaws&logoColor=white)
![Power](https://img.shields.io/badge/Power-18650%20Li--Ion%20%7C%20Deep%20Sleep%2020m-2ea44f?style=flat-square)

Firmware embarcado desenvolvido em C++/Arduino para aquisição autônoma de **temperatura** e **umidade relativa** utilizando uma placa **ESP32-WROOM-32 com suporte integrado para bateria 18650** e sensor digital **Sensirion SHT31**.

O dispositivo opera em ciclos periódicos de **Deep Sleep (20 minutos)** para máxima autonomia energética, despertando apenas pelo tempo necessário para ler o barramento I2C, conectar-se à rede Wi-Fi, autenticar-se em um broker **Eclipse Mosquitto** hospedado em instância **AWS EC2** e publicar a telemetria em formato **JSON**.

---

## Sumário

1. [Arquitetura do Sistema](#arquitetura-do-sistema)
2. [Fluxograma de Operação (Ciclo Deep Sleep)](#fluxograma-de-operação-ciclo-deep-sleep)
3. [Hardware e Pinagem](#hardware-e-pinagem)
4. [Especificação do Protocolo MQTT e Payload](#especificação-do-protocolo-mqtt-e-payload)
5. [Estrutura do Repositório](#estrutura-do-repositório)
6. [Dependências e Compilação (Arduino IDE 2.x)](#dependências-e-compilação-arduino-ide-2x)
7. [Testes e Diagnóstico na AWS EC2](#testes-e-diagnóstico-na-aws-ec2)
8. [Autor](#autor)

---

## Arquitetura do Sistema

```mermaid
flowchart LR
    subgraph Edge["Nó de Campo (Bateria 18650)"]
        SHT31["Sensor SHT31<br/>I2C (0x44)"] -->|SDA / SCL| ESP32["ESP32-WROOM-32<br/>Deep Sleep 20 min"]
    end

    subgraph Network["Conectividade Local"]
        ESP32 -->|Wi-Fi STA 2.4 GHz| AP["Roteador Wi-Fi<br/>(DECO X50)"]
    end

    subgraph AWS["Nuvem AWS (EC2)"]
        AP -->|TCP / Porta 1883<br/>MQTT Publish| BROKER["Mosquitto MQTT Broker<br/>Tópico: sensores/esp32_01/telemetria"]
        BROKER --> CONSUMER["Backend / Banco de Dados / Dashboard<br/>(AWS_CORECHIP_IOT_CLOUD)"]
    end
```

---

## Fluxograma de Operação (Ciclo Deep Sleep)

No ESP32, cada despertar do **Deep Sleep** reinicia a execução a partir da função `setup()`, tornando o `loop()` intencionalmente vazio. Caso o sensor falhe, o Wi-Fi não conecte em até **15 s** ou o broker AWS não responda em até **10 s**, o firmware aborta o ciclo e retorna imediatamente ao modo de baixo consumo para evitar a drenagem da célula 18650.

```mermaid
flowchart TD
    START(["Wakeup RTC Timer<br/>(Início do setup)"]) --> I2C["Inicializa Serial (115200 bps)<br/>e I2C (SDA=21, SCL=22)"]
    I2C --> CHECK_SHT{"SHT31 responde<br/>no endereço 0x44?"}
    CHECK_SHT -- Não --> SLEEP
    CHECK_SHT -- Sim --> READ["Lê Temperatura e Umidade"]
    READ --> CHECK_NAN{"Leituras válidas<br/>(!isnan)?"}
    CHECK_NAN -- Não --> SLEEP
    CHECK_NAN -- Sim --> WIFI{"Conecta ao Wi-Fi<br/>(Timeout: 15s)"}
    WIFI -- Timeout --> SLEEP
    WIFI -- Conectado --> MQTT{"Conecta ao Broker AWS<br/>(Timeout: 10s)"}
    MQTT -- Timeout --> SLEEP
    MQTT -- Conectado --> PUB["Formata JSON e publica em<br/>sensores/esp32_01/telemetria"]
    PUB --> FLUSH["Executa mqtt.loop() + delay(250 ms)<br/>para garantir envio do buffer TCP"]
    FLUSH --> SLEEP["Desconecta MQTT e desliga rádio Wi-Fi<br/>(WIFI_OFF)"]
    SLEEP --> DEEP(["esp_deep_sleep_start()<br/>Dorme por 20 minutos"])
```

---

## Hardware e Pinagem

### Lista de Materiais (BOM)
* **Microcontrolador:** Placa de desenvolvimento **ESP32-WROOM-32** com holder integrado para célula Li-Ion **18650** (3,7 V nominal / 4,2 V plena carga) e circuito regulador 3,3 V onboard.
* **Sensor Ambiental:** Módulo **Sensirion SHT31** (precisão típica de $\pm 0,2\,^\circ\text{C}$ e $\pm 2\%\,\text{UR}$).

### Conexões I2C

| Pino SHT31 | Pino ESP32 | Função | Observação |
| :--- | :--- | :--- | :--- |
| **VIN / VCC** | `3V3` | Alimentação 3,3 V | Não alimentar com 5 V se o módulo não possuir regulador |
| **GND** | `GND` | Referência comum | Terra compartilhado |
| **SDA** | `GPIO 21` | Dados I2C (`Wire`) | Pull-up interno/externo para 3,3 V |
| **SCL** | `GPIO 22` | Clock I2C (`Wire`) | Pull-up interno/externo para 3,3 V |
| **ADDR** | `GND` (padrão) | Seleção de endereço I2C | Define o endereço **`0x44`** (`0x45` se ligado a `3V3`) |

---

## Especificação do Protocolo MQTT e Payload

* **Broker:** Instância AWS EC2 (`MQTT_SERVER`, porta TCP `1883`)
* **Autenticação:** Usuário e senha configurados no Mosquitto (`MQTT_USER` / `MQTT_PASS`)
* **Client ID:** `ESP32_SHT31_01`
* **Tópico de Publicação:** `sensores/esp32_01/telemetria`
* **Intervalo de Amostragem:** `20 minutos` (`1.200.000.000 µs`)

### Exemplo de Payload JSON Publicado

```json
{
  "temperatura": 24.85,
  "umidade": 61.40
}
```

---

## Estrutura do Repositório

```text
ESP32_AWS_MQTT_CORECHIP/
├── mqtt_temp_um/
│   └── mqtt_temp_um.ino    # Código-fonte principal do firmware ESP32 + SHT31 + MQTT
└── README.md               # Documentação técnica do projeto
```

---

## Dependências e Compilação (Arduino IDE 2.x)

### 1. Pacote de Placas (Board Manager)
* **esp32** by *Espressif Systems* (versão `2.0.x` ou `3.x`)
  * Placa selecionada: **`ESP32 Dev Module`**
  * Upload Speed: `921600` (ou `115200` caso necessário)

### 2. Bibliotecas Necessárias (Library Manager)
Instale via **Sketch > Include Library > Manage Libraries...**:
1. **`Adafruit SHT31 Library`** (by *Adafruit*) — e sua dependência `Adafruit BusIO`.
2. **`PubSubClient`** (by *Nick O'Leary*) — cliente MQTT leve para Arduino/ESP32.

### 3. Parâmetros Configuráveis no Sketch (`mqtt_temp_um.ino`)

```cpp
// Rede Wi-Fi
const char* WIFI_SSID     = "DECO X50";
const char* WIFI_PASSWORD = "********";

// Broker MQTT na AWS EC2
const char* MQTT_SERVER   = "54.158.240.197";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "admin_iot";
const char* MQTT_PASS     = "******";
const char* MQTT_CLIENT   = "ESP32_SHT31_01";
const char* MQTT_TOPIC    = "sensores/esp32_01/telemetria";

// Ciclo de Deep Sleep e Timeouts de Proteção
#define TEMPO_SLEEP_MINUTOS 20
const unsigned long TIMEOUT_WIFI_MS = 15000;
const unsigned long TIMEOUT_MQTT_MS = 10000;
```

---

## Testes e Diagnóstico na AWS EC2

### Monitoramento via Serial Monitor (`115200 bps`)
Ao pressionar o botão `EN/RST` da placa ESP32, a saída esperada no monitor serial é:

```text
=== CoreChip IoT | ESP32 + SHT31 (Deep Sleep 20 min -> AWS MQTT) ===
Conectando ao Wi-Fi: DECO X50
....
Wi-Fi conectado! IP: 192.168.68.xxx
Conectando ao Broker AWS (54.158.240.197:1883)... CONECTADO!
Publicando em sensores/esp32_01/telemetria -> {"temperatura": 25.10, "umidade": 58.30}
Pacote entregue com sucesso na AWS!
Entrando em Deep Sleep por 20 minutos...
```

### Assinatura do Tópico Diretamente no Servidor EC2
Para validar o recebimento em tempo real via terminal SSH na EC2:

```bash
mosquitto_sub -h localhost -p 1883 -u admin_iot -P 151805 -t "sensores/#" -v
```

### Tabela Rápida de Códigos de Retorno (`mqtt.state()`)

| Código (`rc`) | Significado | Ação Recomendada |
| :---: | :--- | :--- |
| `0` | `MQTT_CONNECTED` | Conexão estabelecida com sucesso |
| `-2` | `MQTT_CONNECT_FAILED` | Verificar Security Group da AWS (porta TCP `1883` liberada) e `listener 1883 0.0.0.0` no `mosquitto.conf` |
| `4` | `MQTT_CONNECT_BAD_CREDENTIALS` | Conferir `MQTT_USER` e `MQTT_PASS` no arquivo de senhas do Mosquitto |
| `5` | `MQTT_CONNECT_UNAUTHORIZED` | Verificar permissões de leitura/escrita (ACL) e `allow_anonymous false` no broker |

---

## Autor

**Robison Egydio Lopes Junior** — *CoreChip IoT*  
GitHub: [@robisonjunior](https://github.com/robisonjunior)