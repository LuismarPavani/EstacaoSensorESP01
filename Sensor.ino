/*
 * SENSOR DHT11 E HISTÓRICO DE 12 H
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/**
 * A cada SENSOR_MS: lê o DHT, aplica a calibração e soma na média do próximo envio. Três falhas
 * seguidas marcam o sensor com falha (a página e o painel avisam); a última leitura boa continua.
 */
void leSensor(unsigned long ms) {
  if ((long)(ms - proxSensor) < 0) return;
  proxSensor = ms + SENSOR_MS;
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    if (sensorFalhas < 255) sensorFalhas++;
    if (sensorFalhas == 3) {
      sensorOk = false;
      Serial.println(F("Sensor: sem leitura (3 falhas seguidas)"));
      logEvento(F("Sensor DHT11: falha na leitura"));
    }
    return;
  }
  bool falhava = sensorFalhas >= 3;
  sensorFalhas = 0;
  tempLida = t;
  umidLida = h;
  tempC = t + ajusteT10 / 10.0f;
  umidC = h + ajusteH;
  if (umidC < 0) umidC = 0;
  if (umidC > 100) umidC = 100;
  sensorOk = true;
  sensorJaLeu = true;
  if (falhava) logEvento(F("Sensor DHT11: voltou a ler"));
  somaT += tempC;
  somaH += umidC;
  if (nMedia < 65000) nMedia++;
}

/** Recomeça a média do envio (depois de enviar ou ao mudar a calibração). */
void zeraMedia() {
  somaT = 0;
  somaH = 0;
  nMedia = 0;
}

/** A cada 15 min: guarda a leitura atual no histórico de 12 h (ou um ponto vazio, sem sensor). */
void guardaHistorico(unsigned long ms) {
  if ((long)(ms - proxHist) < 0) return;
  proxHist = ms + HIST_MS;
  histT[histHead] = sensorOk ? (int16_t)lroundf(tempC * 10.0f) : HIST_VAZIO;
  histH[histHead] = sensorOk ? (uint8_t)lroundf(umidC) : 255;
  histHead = (histHead + 1) % HIST_N;
  if (histCount < HIST_N) histCount++;
}
