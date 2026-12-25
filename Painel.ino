/*
 * PAINEL WEB (API REST): o mesmo formato da Estação Meteorológica
 *
 * O painel aceita sem mudanças: os campos de bateria, energia e tela vão vazios. Sem cidade salva,
 * o ESP aparece no painel sem o tempo; com as coordenadas, o painel identifica a cidade por elas.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** ID do chip em hexadecimal minúsculo (ex.: 'a1b2c3'). */
String chipHex() {
  String s = String(ESP.getChipId(), HEX);
  s.toLowerCase();
  return s;
}

/** device_id enviado ao painel: o salvo em /config ou, se vazio, 'esp8266-<chip>'. */
String idDispositivo() {
  if (apiDeviceId.length() > 0) return apiDeviceId;
  return String(F("esp8266-")) + chipHex();
}

/** true se a URL e a DEVICE_KEY estão preenchidas. */
bool painelConfigurado() {
  return apiUrl.length() > 0 && deviceKey.length() > 0;
}

/**
 * Corpo JSON do envio. Temperatura e umidade: a média das leituras desde o último envio (ou a última
 * leitura boa, sem leituras novas). sensor_ok false avisa o painel que o sensor parou.
 */
String montaPayload() {
  float t = nMedia ? somaT / nMedia : tempC;
  float h = nMedia ? somaH / nMedia : umidC;
  if (t < -40) t = -40;
  if (t > 85) t = 85;
  int rssi = WiFi.RSSI();
  String chip = chipHex();
  chip.toUpperCase();
  String j;
  j.reserve(560);
  j = F("{\"device_id\":\"");
  j += jsonEscape(idDispositivo());
  j += F("\",\"temperature\":");
  j += String(t, 1);
  j += F(",\"humidity\":");
  j += String(h, 1);
  j += F(",\"city_id\":null,\"city_name\":\"");
  j += jsonEscape(cidadeNome);
  j += F("\",\"lat\":");
  j += coordOk ? String(cidadeLat, 4) : String(F("null"));
  j += F(",\"lon\":");
  j += coordOk ? String(cidadeLon, 4) : String(F("null"));
  j += F(",\"ip\":\"");
  j += WiFi.localIP().toString();
  j += F("\",\"rssi\":");
  j += String(rssi);
  j += F(",\"rssi_pct\":");
  j += String(qualidadeSinal(rssi));
  j += F(",\"firmware\":\"esp01-" FIRMWARE_VERSAO "\"");
  j += F(",\"battery_active\":false,\"battery\":0,\"battery_voltage\":0.00,\"external_power\":null,\"charge_state\":null");
  j += F(",\"sensor_ok\":");
  j += (sensorOk && sensorJaLeu) ? F("true") : F("false");
  j += F(",\"uptime_s\":");
  j += String(millis() / 1000UL);
  j += F(",\"reset_reason\":\"");
  j += jsonEscape(ESP.getResetReason());
  j += F("\",\"free_heap\":");
  j += String(ESP.getFreeHeap());
  j += F(",\"chip_id\":\"");
  j += chip;
  j += F("\",\"send_interval_s\":");
  j += String((unsigned long)intervaloMin * 60UL);
  j += '}';
  return j;
}

/**
 * Envia a leitura ao painel (HTTP ou HTTPS sem validar o certificado). Guarda o resultado para a
 * página e o registro; com sucesso, recomeça a média.
 */
bool enviaPainel() {
  if (!painelConfigurado()) {
    apiUltimoMsg = F("URL e DEVICE_KEY não configuradas");
    return false;
  }
  apiTentou = true;
  apiUltimoMs = millis();
  apiUltimoOk = false;
  apiUltimoDurMs = 0;
  if (WiFi.status() != WL_CONNECTED) {
    apiUltimoMsg = F("sem WiFi");
    logEvento(F("Painel: sem WiFi"));
    return false;
  }
  String corpo = montaPayload();
  bool https = apiUrl.startsWith(F("https://"));
  WiFiClient clientPlain;
  WiFiClientSecure clientTls;
  HTTPClient http;
  http.setTimeout(10000);
  http.setReuse(false);
  bool iniciou;
  if (https) {
    clientTls.setInsecure();
    clientTls.setBufferSizes(API_TLS_RX_BUF, 512);
    iniciou = http.begin(clientTls, apiUrl);
  } else {
    iniciou = http.begin(clientPlain, apiUrl);
  }
  if (!iniciou) {
    apiUltimoMsg = F("URL inválida");
    logEvento(F("Painel: URL inválida"));
    return false;
  }
  http.addHeader(F("Content-Type"), F("application/json"));
  http.addHeader(F("x-device-key"), deviceKey);
  unsigned long t0 = millis();
  int codigo = http.POST(corpo);
  apiUltimoDurMs = millis() - t0;
  if (codigo > 0) apiUltimoMsg = String(F("HTTP ")) + String(codigo);
  else apiUltimoMsg = HTTPClient::errorToString(codigo);
  http.end();
  apiUltimoOk = codigo >= 200 && codigo < 300;
  if (apiUltimoOk) zeraMedia();
  Serial.println(F("Painel -> ") + apiUltimoMsg);
  logEvento(F("Painel: ") + apiUltimoMsg + F(" (") + String(apiUltimoDurMs / 1000.0f, 1) + F(" s)"));
  return apiUltimoOk;
}
