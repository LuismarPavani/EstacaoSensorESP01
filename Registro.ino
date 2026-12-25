/*
 * REGISTRO DE EVENTOS (/config → Registro)
 *
 * Anel fixo na RAM (LOG_BYTES, ~21 eventos com 1 KB); começa vazio a cada boot. Só eventos: ligar,
 * WiFi, envio ao painel, sensor, login, senha, ajustes, firmware e backup.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** Registra um evento com a hora (da internet, ou o tempo desde que ligou) e até 43 bytes de texto. */
void logEvento(const String& msg) {
  LogEntrada& e = logBuf[logHead];
  time_t agora = time(nullptr);
  e.quando = (agora > 100000) ? (int32_t)agora : -(int32_t)(millis() / 1000UL) - 1;
  size_t n = msg.length();
  if (n > sizeof(e.txt) - 1) {
    n = sizeof(e.txt) - 1;
    while (n > 0 && ((uint8_t)msg[n] & 0xC0) == 0x80) n--;   // não corta uma letra acentuada no meio
  }
  memcpy(e.txt, msg.c_str(), n);
  e.txt[n] = 0;
  logHead = (logHead + 1) % LOG_LINHAS;
  if (logCount < LOG_LINHAS) logCount++;
  logUltimoMs = millis();
}

/** Registra o resultado de um ajuste (o texto da mensagem, sem o ícone). */
void logAjuste(const char* r) {
  if (!strncmp_P(r, PSTR("envio"), 5) || !strncmp_P(r, PSTR("senha"), 5) || !strncmp_P(r, PSTR("fw"), 2)) return;   // já têm evento próprio
  bool erro = false;
  String m = msgConfig(String(r), erro);
  if (m.length() == 0) return;
  int sp = m.indexOf(' ');
  if (sp > 0 && sp <= 7 && (uint8_t)m[0] >= 0xE2) m.remove(0, sp + 1);
  logEvento((erro ? F("Recusado: ") : F("Ajuste: ")) + m);
}

/** Nível pelo texto: 'E' erro, 'A' aviso, 'O' ok, 'I' informação. */
char logNivel(const char* txt) {
  if (!strncmp_P(txt, PSTR("Painel: "), 8)) return strncmp_P(txt + 8, PSTR("HTTP 2"), 6) ? 'E' : 'O';
  if (!strncmp_P(txt, PSTR("Ligado"), 6))
    return (strstr_P(txt, PSTR("Exception")) || strstr_P(txt, PSTR("Watchdog"))) ? 'A' : 'I';
  if (!strncmp_P(txt, PSTR("Firmware baixado"), 16) || !strncmp_P(txt, PSTR("Backup"), 6)) return 'I';
  if (!strncmp_P(txt, PSTR("Recusado"), 8) || strstr_P(txt, PSTR("falh")) || strstr_P(txt, PSTR("caiu")) ||
      strstr_P(txt, PSTR("errada"))) return 'E';
  if (strstr_P(txt, PSTR("sem rede")) || strstr_P(txt, PSTR("portal"))) return 'A';
  if (strstr_P(txt, PSTR("voltou")) || strstr_P(txt, PSTR("Login na")) || strstr_P(txt, PSTR("Ajuste:")) ||
      strstr_P(txt, PSTR("trocada"))) return 'O';
  return 'I';
}

/** Hora de um evento: 'HH:MM:SS' (hoje), 'DD/MM HH:MM' (outro dia) ou '+HH:MM:SS' desde que ligou. */
String logHora(int32_t quando) {
  char b[24];
  if (quando > 0) {
    time_t t = quando;
    struct tm ev = *localtime(&t);
    time_t agora = time(nullptr);
    struct tm hoje = *localtime(&agora);
    if (ev.tm_yday == hoje.tm_yday && ev.tm_year == hoje.tm_year)
      snprintf(b, sizeof(b), "%02d:%02d:%02d", (uint8_t)ev.tm_hour, (uint8_t)ev.tm_min, (uint8_t)ev.tm_sec);
    else
      snprintf(b, sizeof(b), "%02d/%02d %02d:%02d", (uint8_t)ev.tm_mday, (uint8_t)(ev.tm_mon + 1), (uint8_t)ev.tm_hour, (uint8_t)ev.tm_min);
  } else {
    uint32_t s = (uint32_t)(-(quando + 1));
    snprintf(b, sizeof(b), "+%02lu:%02d:%02d", (unsigned long)(s / 3600UL), (uint8_t)(s / 60UL % 60UL), (uint8_t)(s % 60UL));
  }
  return String(b);
}

/** POST /log/limpar (com login): esvazia o registro. */
void handleLogLimpar() {
  if (!requisicaoSegura() || !exigeLogin()) return;
  logHead = 0;
  logCount = 0;
  redireciona("log_limpo");
}

/** Seção Registro: botões e a lista em estilo de console, do mais novo para o mais antigo. */
void cfgLog(const String& r) {
  cfgCabecalho(F("Registro"), F("/config"), F("Configurações"), r);
  server.sendContent_P(LOG_HTML);
  String h = F("<div class=\"con\" id=\"lg\">");
  if (logCount == 0) h += F("<div class=\"ln\"><span class=\"vz\">Nenhum evento ainda.</span></div>");
  for (uint8_t k = 0; k < logCount; k++) {
    const LogEntrada& e = logBuf[(logHead + LOG_LINHAS - 1 - k) % LOG_LINHAS];
    char n = logNivel(e.txt);
    h += F("<div class=\"ln\"><span class=\"hr\">");
    h += logHora(e.quando);
    h += F("</span><span class=\"nv ");
    h += (n == 'E') ? F("e\">ERRO") : (n == 'A') ? F("a\">AVISO") : (n == 'O') ? F("o\">OK") : F("i\">INFO");
    h += F("</span><span class=\"tx\">");
    h += htmlEsc(String(e.txt));
    h += F("</span></div>");
    if (h.length() > 500) {
      server.sendContent(h);
      h = "";
    }
  }
  h += F("</div><div class=\"note\">Até ");
  h += String((unsigned)LOG_LINHAS);
  h += F(" eventos, na RAM: o registro começa vazio a cada vez que o sensor liga.</div>");
  cfgRodape(h);
}
