/*
 * EstacaoConfig.example.h: MODELO do arquivo de senhas e configurações da Estação Sensor ESP-01S.
 *
 * Como usar:
 *   1. Copie este arquivo para "EstacaoConfig.h", na mesma pasta do EstacaoSensorESP01.ino.
 *   2. No EstacaoConfig.h, troque as senhas (OTA_SENHA, PORTAL_SENHA e CONFIG_SENHA).
 *   3. Compile e grave.
 *
 * Este modelo pode ser publicado: não tem senhas reais. O EstacaoConfig.h, sim, tem.
 */

#pragma once

// ==========================================================================================
//  SENHAS E CHAVES
// ==========================================================================================

// ---- OTA: senha pedida pela Arduino IDE ao enviar firmware pela rede ----------------------
#define OTA_SENHA          "troque-esta-senha"

// ---- Portal de configuração do WiFi (rede que o ESP cria quando não conhece o WiFi) -------
// A senha protege a rede do portal (WPA2) e precisa ter de 8 a 63 caracteres.
#define PORTAL_SSID        "EstacaoSensor"
#define PORTAL_SENHA       "troque-esta-senha"

// ---- Senha PADRÃO da /config (de fábrica) -------------------------------------------------
// Vale até ser trocada em /config → Sistema → Segurança; o reset geral volta a ela.
// "" = sem senha (a /config fica aberta para qualquer um na rede; não recomendado).
#define CONFIG_SENHA       "troque-esta-senha"
#define LOGIN_DIAS         30

// ---- Painel web: padrões (também dá para configurar em /config → Painel e envio) ---------
#define API_URL_PADRAO     ""             // ex.: "https://SEU-APP.vercel.app/api/readings"
#define DEVICE_KEY_PADRAO  ""

// Impede gravar com uma senha de portal que o WiFi recusaria (o portal abriria sem senha)
static_assert(sizeof(PORTAL_SENHA) - 1 >= 8 && sizeof(PORTAL_SENHA) - 1 <= 63,
              "PORTAL_SENHA precisa ter de 8 a 63 caracteres (WPA2).");

// ==========================================================================================
//  PLACA: módulo "ESP-01/01S DHT11" (o botão da placa é o RST)
// ==========================================================================================
#define PIN_DHT            2              // GPIO2: o dado do DHT11 no módulo
#define DHT_MODELO         DHT11          // DHT11 no módulo; DHT22 se trocar o sensor

// ==========================================================================================
//  CONFIGURAÇÕES DO PROJETO
// ==========================================================================================
#define FIRMWARE_VERSAO    "1.0.0"
#define HOSTNAME           "EstacaoSensor-"   // + ID do chip (ex.: EstacaoSensor-a1b2c3)
#define NOME_PADRAO        "Sensor"           // nome mostrado na página (muda em /config → Sensor)

#define NTP_SERVIDOR_1     "a.st1.ntp.br"
#define NTP_SERVIDOR_2     "pool.ntp.org"
#define NTP_SERVIDOR_3     "time.google.com"
#define FUSO_PADRAO_MIN    -180           // minutos em relação ao UTC (-180 = Brasília)

#define INTERVALO_PADRAO_MIN 15           // envio ao painel: 5, 10, 15, 30 ou 60 min
#define SENSOR_MS          10000UL        // leitura do sensor a cada 10 s (o valor enviado é a média)
#define PORTAL_TEMPO_S     300            // o portal do WiFi fica aberto por até 5 min e o ESP reinicia
#define RESET_JANELA_MS    3000UL         // RST apertado de novo antes disso conta como "seguido"

#define OTA_IDE            0              // 0 = firmware só pelo navegador (padrão: ~30 KB a menos, para caber a atualização em 1 MB); 1 = também pela porta de rede da IDE
#define LOG_BYTES          1024           // RAM do registro de eventos: 1024 = ~21 eventos
#define API_TLS_RX_BUF     1024           // buffer de recepção do HTTPS
