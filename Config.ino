/*
 * AJUSTES SALVOS (EEPROM) E FUSO HORÁRIO
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** true para os intervalos de envio aceitos (minutos). */
bool intervaloValido(int m) {
  return m == 5 || m == 10 || m == 15 || m == 30 || m == 60;
}

/**
 * Lê os ajustes da EEPROM. O sal do login e a senha trocada valem mesmo sem o resto salvo (são
 * gravados à parte). Sem nada salvo, ficam os padrões do EstacaoConfig.h.
 */
void carregaConfig() {
  Config c;
  EEPROM.get(0, c);
  if (c.sessaoOk == 0xA5) {
    memcpy(sessaoSal, c.sessaoSal, sizeof(sessaoSal));
    sessaoSalOk = true;
  }
  if (c.senhaOk == 0xA5) {
    memcpy(senhaSal, c.senhaSal, sizeof(senhaSal));
    memcpy(senhaHash, c.senhaHash, sizeof(senhaHash));
    senhaQuando = c.senhaQuando;
    senhaPropria = true;
  }
  if (c.magic != CFG_MAGIC) return;
  c.nome[sizeof(c.nome) - 1] = 0;
  c.apiUrl[sizeof(c.apiUrl) - 1] = 0;
  c.deviceKey[sizeof(c.deviceKey) - 1] = 0;
  c.deviceId[sizeof(c.deviceId) - 1] = 0;
  c.cidade[sizeof(c.cidade) - 1] = 0;
  if (c.nome[0]) nomeSensor = String(c.nome);
  if (intervaloValido(c.intervalo)) intervaloMin = c.intervalo;
  if (c.ajusteT10 >= -100 && c.ajusteT10 <= 100) ajusteT10 = c.ajusteT10;
  if (c.ajusteH >= -20 && c.ajusteH <= 20) ajusteH = c.ajusteH;
  apiUrl = String(c.apiUrl);
  deviceKey = String(c.deviceKey);
  apiDeviceId = String(c.deviceId);
  cidadeNome = String(c.cidade);
  if (c.coordOk == 0xA5 && c.lat >= -90 && c.lat <= 90 && c.lon >= -180 && c.lon <= 180) {
    coordOk = true;
    cidadeLat = c.lat;
    cidadeLon = c.lon;
  }
  if (c.fuso >= -720 && c.fuso <= 840) fusoMin = c.fuso;
  horarioVerao = (c.verao == 1);
}

/** Grava todos os ajustes atuais (inclusive o sal do login e a senha trocada, que não podem se perder). */
void salvaConfig() {
  Config c;
  memset(&c, 0, sizeof(c));
  c.magic = CFG_MAGIC;
  nomeSensor.toCharArray(c.nome, sizeof(c.nome));
  c.intervalo = intervaloMin;
  c.ajusteT10 = ajusteT10;
  c.ajusteH = ajusteH;
  apiUrl.toCharArray(c.apiUrl, sizeof(c.apiUrl));
  deviceKey.toCharArray(c.deviceKey, sizeof(c.deviceKey));
  apiDeviceId.toCharArray(c.deviceId, sizeof(c.deviceId));
  cidadeNome.toCharArray(c.cidade, sizeof(c.cidade));
  c.coordOk = coordOk ? 0xA5 : 0;
  c.lat = cidadeLat;
  c.lon = cidadeLon;
  c.fuso = fusoMin;
  c.verao = horarioVerao ? 1 : 0;
  c.sessaoOk = sessaoSalOk ? 0xA5 : 0;
  memcpy(c.sessaoSal, sessaoSal, sizeof(sessaoSal));
  c.senhaOk = senhaPropria ? 0xA5 : 0;
  memcpy(c.senhaSal, senhaSal, sizeof(senhaSal));
  memcpy(c.senhaHash, senhaHash, sizeof(senhaHash));
  c.senhaQuando = senhaQuando;
  EEPROM.put(0, c);
  EEPROM.commit();
}

/** Apaga todos os ajustes (reset geral): a senha volta à CONFIG_SENHA. */
void limpaConfig() {
  for (size_t k = 0; k < sizeof(Config); k++) EEPROM.write(k, 0xFF);
  EEPROM.commit();
}

/** (Re)configura o NTP com o fuso e o horário de verão. */
void aplicaFuso() {
  configTime((int)fusoMin * 60, horarioVerao ? 3600 : 0, NTP_SERVIDOR_1, NTP_SERVIDOR_2, NTP_SERVIDOR_3);
}
