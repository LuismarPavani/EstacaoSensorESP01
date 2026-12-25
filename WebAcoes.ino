/*
 * AÇÕES DA /config (POST) E BACKUP DAS CONFIGURAÇÕES
 *
 * Todo POST passa por requisicaoSegura() (CSRF) e exigeLogin(). Cada ação volta para a seção com o
 * código da mensagem (redireciona).
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** Lê um número com até uma casa decimal ('-3.2' ou '-3,2'); devolve false se não for número. */
bool leDecimal(String s, float& out) {
  s.trim();
  s.replace(',', '.');
  if (s.length() == 0 || s.length() > 8) return false;
  bool digito = false;
  for (size_t k = 0; k < s.length(); k++) {
    char c = s[k];
    if (isDigit(c)) digito = true;
    else if (!(c == '.' || (k == 0 && (c == '-' || c == '+')))) return false;
  }
  if (!digito) return false;
  out = s.toFloat();
  return true;
}

/** POST /sensor: nome, ajuste da temperatura (-10 a +10 °C) e da umidade (-20 a +20 %). */
void handleSensor() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  String nome = server.arg(F("nome"));
  nome.trim();
  if (nome.length() < 1 || nome.length() > 24) { redireciona("nome_erro"); return; }
  float t, h;
  if (!leDecimal(server.arg(F("ajT")), t) || !leDecimal(server.arg(F("ajH")), h) || t < -10 || t > 10 || h < -20 || h > 20) {
    redireciona("sensor_erro");
    return;
  }
  nomeSensor = nome;
  ajusteT10 = (int16_t)lroundf(t * 10.0f);
  ajusteH = (int8_t)lroundf(h);
  if (sensorJaLeu) {                    // já mostra a leitura com o ajuste novo
    tempC = tempLida + ajusteT10 / 10.0f;
    umidC = constrain(umidLida + ajusteH, 0.0f, 100.0f);
  }
  zeraMedia();                          // a média do próximo envio já sai com o ajuste novo
  salvaConfig();
  redireciona("sensor_ok");
}

/** true se o ID do dispositivo só tem letras, números, - _ . (até 32). */
bool idValido(const String& s) {
  if (s.length() > 32) return false;
  for (size_t k = 0; k < s.length(); k++) {
    char c = s[k];
    if (!(isAlphaNumeric(c) || c == '-' || c == '_' || c == '.')) return false;
  }
  return true;
}

/** POST /painel: intervalo, URL, DEVICE_KEY (em branco mantém) e ID do dispositivo. */
void handlePainel() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  int iv = server.arg(F("intervalo")).toInt();
  String url = server.arg(F("url"));
  String chave = server.arg(F("chave"));
  String id = server.arg(F("id"));
  url.trim();
  chave.trim();
  id.trim();
  if (!intervaloValido(iv)) { redireciona("intervalo_erro"); return; }
  if (url.length() && (url.length() > 120 || url.indexOf(' ') >= 0 ||
                       !(url.startsWith(F("http://")) || url.startsWith(F("https://"))))) { redireciona("url_erro"); return; }
  if (chave.length() && (chave.length() < 8 || chave.length() > 64 || chave.indexOf(' ') >= 0)) { redireciona("chave_erro"); return; }
  if (!idValido(id)) { redireciona("id_erro"); return; }
  bool mudouIv = iv != intervaloMin;
  intervaloMin = (uint8_t)iv;
  apiUrl = url;
  if (chave.length()) deviceKey = chave;
  apiDeviceId = id;
  salvaConfig();
  if (mudouIv) proxEnvio = millis() + (unsigned long)intervaloMin * 60000UL;
  redireciona("painel_ok");
}

/** POST /enviar: envia uma leitura agora (o botão no lugar do botão físico). */
void handleEnviar() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  bool ok = enviaPainel();
  proxEnvio = millis() + (unsigned long)intervaloMin * 60000UL;
  redireciona(ok ? "envio_ok" : "envio_erro");
}

/** POST /cidade: nome e coordenadas; latitude e longitude em branco removem a cidade. */
void handleCidade() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  String nome = server.arg(F("cidade"));
  String la = server.arg(F("lat")), lo = server.arg(F("lon"));
  nome.trim();
  la.trim();
  lo.trim();
  if (la.length() == 0 && lo.length() == 0) {
    coordOk = false;
    cidadeNome = "";
    salvaConfig();
    redireciona("cidade_limpa");
    return;
  }
  float lat, lon;
  if (!leDecimal(la.substring(0, 8), lat) || !leDecimal(lo.substring(0, 8), lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) {
    redireciona("coord_erro");
    return;
  }
  cidadeNome = nome.substring(0, 40);
  cidadeLat = lat;
  cidadeLon = lon;
  coordOk = true;
  salvaConfig();
  redireciona("cidade_ok");
}

/** POST /hora: fuso (minutos, de hora em hora) e horário de verão. */
void handleHora() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  int f = server.arg(F("fuso")).toInt();
  if (f < -720 || f > 840 || f % 60 != 0) { redireciona("fuso_erro"); return; }
  fusoMin = (int16_t)f;
  horarioVerao = server.arg(F("verao")).equals(F("1"));
  aplicaFuso();
  salvaConfig();
  redireciona("hora_ok");
}

/** Resposta simples (página escura) para as ações que reiniciam o ESP. */
void respostaReinicio(PGM_P texto) {
  String h = F("<!DOCTYPE html><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">" FAVICON_LINK
               "<body style=\"font-family:system-ui,sans-serif;background:#07101e;color:#fff;padding:24px;line-height:1.5\"><p>");
  h += FPSTR(texto);
  h += F("</p></body>");
  server.send(200, "text/html; charset=utf-8", h);
  delay(500);
}

/** POST /portal: abre o portal do WiFi (o servidor web para enquanto ele está aberto). */
void handlePortal() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  respostaReinicio(PSTR("Portal aberto: conecte-se à rede <b>" PORTAL_SSID "</b> para configurar o WiFi. O sensor reinicia ao terminar (ou em 5 min)."));
  logEvento(F("WiFi: portal aberto pela página"));
  server.stop();
  abrePortal();
}

/** POST /reset-wifi: apaga o WiFi salvo e reinicia (abre o portal no boot). */
void handleResetWiFi() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  respostaReinicio(PSTR("WiFi apagado. Reiniciando... Conecte-se à rede <b>" PORTAL_SSID "</b> para configurar de novo."));
  wifiManager.resetSettings();
  ESP.restart();
}

/** POST /reiniciar: só reinicia (a página volta para Sistema em 15 s). */
void handleReiniciar() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  server.send_P(200, "text/html; charset=utf-8",
                PSTR("<!DOCTYPE html><meta charset=\"utf-8\"><meta http-equiv=\"refresh\" content=\"15;url=/config?s=sistema&amp;a=man\">"
                     "<body style=\"font-family:system-ui,sans-serif;background:#07101e;color:#fff;padding:24px\">"
                     "<p>Reiniciando o ESP... A página volta sozinha em uns 15 s.</p></body>"));
  delay(500);
  ESP.restart();
}

/** POST /reset-geral: apaga o WiFi e os ajustes (a senha volta à padrão) e reinicia. */
void handleResetGeral() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  respostaReinicio(PSTR("Reset geral feito. Reiniciando... Conecte-se à rede <b>" PORTAL_SSID "</b> para configurar de novo."));
  limpaConfig();
  wifiManager.resetSettings();
  ESP.restart();
}

// ---- BACKUP DAS CONFIGURAÇÕES ----------------------------------------------------------------

/**
 * GET /exportar (com login): baixa sensor-<chip>.json com os ajustes (inclusive a DEVICE_KEY). Sem o
 * WiFi, as senhas e o ID do dispositivo.
 */
void handleExportar() {
  if (!exigeLogin()) return;
  String j;
  j.reserve(520);
  j = F("{\"formato\":1,\"projeto\":\"sensor-esp01\",\"firmware\":\"" FIRMWARE_VERSAO "\",\"chip\":\"");
  j += chipHex();
  j += F("\",\"nome\":\"");
  j += jsonEscape(nomeSensor);
  j += F("\",\"intervalo\":");
  j += String(intervaloMin);
  j += F(",\"ajT\":");
  j += String(ajusteT10 / 10.0f, 1);
  j += F(",\"ajH\":");
  j += String(ajusteH);
  j += F(",\"url\":\"");
  j += jsonEscape(apiUrl);
  j += F("\",\"chave\":\"");
  j += jsonEscape(deviceKey);
  j += F("\",\"cidade\":\"");
  j += jsonEscape(cidadeNome);
  j += F("\",\"lat\":");
  j += coordOk ? String(cidadeLat, 4) : String(F("null"));
  j += F(",\"lon\":");
  j += coordOk ? String(cidadeLon, 4) : String(F("null"));
  j += F(",\"fuso\":");
  j += String(fusoMin);
  j += F(",\"verao\":");
  j += horarioVerao ? F("true") : F("false");
  j += '}';
  server.sendHeader(F("Content-Disposition"), String(F("attachment; filename=\"sensor-")) + chipHex() + F(".json\""));
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.send(200, "application/json", j);
}

/**
 * Valor do campo 'chave' num JSON de um nível só (como o do backup): o texto (sem as aspas, com \" e \\
 * desfeitos) ou o número/true/false/null. achou = false se o campo não existe.
 */
String jsonCampo(const String& j, const char* chave, bool& achou) {
  achou = false;
  String k = String('"') + chave + F("\":");
  int i = j.indexOf(k);
  if (i < 0) return String();
  i += k.length();
  while (i < (int)j.length() && j[i] == ' ') i++;
  achou = true;
  String v;
  if (i < (int)j.length() && j[i] == '"') {
    for (int p = i + 1; p < (int)j.length(); p++) {
      char c = j[p];
      if (c == '\\' && p + 1 < (int)j.length()) { v += j[++p]; continue; }
      if (c == '"') break;
      v += c;
    }
    return v;
  }
  for (int p = i; p < (int)j.length() && j[p] != ',' && j[p] != '}'; p++) v += j[p];
  v.trim();
  return v;
}

/**
 * POST /importar (com login): aplica um backup do sensor. Cada campo é conferido com as regras da
 * /config; campo ausente ou inválido mantém o atual; chave em branco mantém a atual. Mantém o ID,
 * a senha e o WiFi. Grava e reinicia.
 */
void handleImportar() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  String j = server.arg(F("cfg"));
  bool a;
  if (j.length() > 2048 || !jsonCampo(j, "formato", a).equals(F("1")) || !jsonCampo(j, "projeto", a).equals(F("sensor-esp01"))) {
    respostaReinicio(PSTR("⚠️ Este arquivo não é um backup da Estação Sensor ESP-01S. Nada foi alterado. <a href=\"/config?s=sistema&amp;a=man\" style=\"color:#81d4fa\">Voltar</a>"));
    return;
  }
  uint8_t ignorados = 0;
  String v = jsonCampo(j, "nome", a);
  if (a) { v.trim(); if (v.length() >= 1 && v.length() <= 24) nomeSensor = v; else ignorados++; }
  v = jsonCampo(j, "intervalo", a);
  if (a) { if (intervaloValido(v.toInt())) intervaloMin = (uint8_t)v.toInt(); else ignorados++; }
  float f;
  v = jsonCampo(j, "ajT", a);
  if (a) { if (leDecimal(v, f) && f >= -10 && f <= 10) ajusteT10 = (int16_t)lroundf(f * 10.0f); else ignorados++; }
  v = jsonCampo(j, "ajH", a);
  if (a) { if (leDecimal(v, f) && f >= -20 && f <= 20) ajusteH = (int8_t)lroundf(f); else ignorados++; }
  v = jsonCampo(j, "url", a);
  if (a) {
    if (v.length() == 0 || (v.length() <= 120 && v.indexOf(' ') < 0 && (v.startsWith(F("http://")) || v.startsWith(F("https://"))))) apiUrl = v;
    else ignorados++;
  }
  v = jsonCampo(j, "chave", a);
  if (a && v.length()) { if (v.length() >= 8 && v.length() <= 64 && v.indexOf(' ') < 0) deviceKey = v; else ignorados++; }
  String la = jsonCampo(j, "lat", a), lo = jsonCampo(j, "lon", a);
  float lat, lon;
  if (la.equals(F("null"))) coordOk = false;
  else if (leDecimal(la.substring(0, 8), lat) && leDecimal(lo.substring(0, 8), lon) && lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180) {
    cidadeLat = lat;
    cidadeLon = lon;
    coordOk = true;
  } else if (la.length()) ignorados++;
  v = jsonCampo(j, "cidade", a);
  if (a) cidadeNome = v.substring(0, 40);
  v = jsonCampo(j, "fuso", a);
  if (a) { int fu = v.toInt(); if (fu >= -720 && fu <= 840 && fu % 60 == 0) fusoMin = (int16_t)fu; else ignorados++; }
  v = jsonCampo(j, "verao", a);
  if (a) horarioVerao = v.equals(F("true"));
  salvaConfig();
  String ev = F("Backup importado");
  if (ignorados) ev += String(F(" (")) + String(ignorados) + F(" ignorados)");
  logEvento(ev);
  respostaReinicio(ignorados ? PSTR("Backup importado (alguns campos inválidos foram ignorados). Reiniciando... A página volta em uns 15 s.")
                             : PSTR("Backup importado. Reiniciando... A página volta em uns 15 s."));
  ESP.restart();
}
