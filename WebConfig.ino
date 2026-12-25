/*
 * /config: MENU E SEÇÕES (Sensor, Painel e envio, Cidade, WiFi, Data e hora, Sistema em 3 abas)
 *
 * Cada seção é uma página pequena, enviada em partes (chunked): nenhuma página inteira fica na RAM.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

// ---- PEÇAS COMUNS ----------------------------------------------------------------------------

/** Linha 'rótulo · valor'. */
String linha(const __FlashStringHelper* k, const String& v) {
  String s = F("<div class=\"it\"><span class=\"tx\">");
  s += k;
  s += F("</span><span class=\"val\">");
  s += v;
  s += F("</span></div>");
  return s;
}

/** Linha com texto pequeno embaixo do rótulo. */
String linhaSub(const __FlashStringHelper* k, const String& sub, const String& v) {
  String s = F("<div class=\"it\"><span class=\"tx\">");
  s += k;
  s += F("<small>");
  s += sub;
  s += F("</small></span><span class=\"val\">");
  s += v;
  s += F("</span></div>");
  return s;
}

/** Texto da mensagem de resultado (código 'r' que volta depois de salvar). erro = true para avisos. */
String msgConfig(const String& r, bool& erro) {
  String m;
  if (r.equals(F("sensor_ok"))) m = F("✅ Ajustes do sensor salvos.");
  else if (r.equals(F("sensor_erro"))) m = F("⚠️ Ajuste inválido: temperatura de -10 a +10 °C e umidade de -20 a +20 %.");
  else if (r.equals(F("nome_erro"))) m = F("⚠️ Nome inválido: de 1 a 24 caracteres.");
  else if (r.equals(F("painel_ok"))) m = F("✅ Dados do painel salvos.");
  else if (r.equals(F("url_erro"))) m = F("⚠️ URL inválida: use http:// ou https:// e não deixe espaços.");
  else if (r.equals(F("id_erro"))) m = F("⚠️ ID do dispositivo inválido: até 32 caracteres (letras, números, - _ .).");
  else if (r.equals(F("chave_erro"))) m = F("⚠️ DEVICE_KEY inválida: de 8 a 64 caracteres, sem espaços.");
  else if (r.equals(F("intervalo_erro"))) m = F("⚠️ Intervalo inválido.");
  else if (r.equals(F("envio_ok"))) m = F("✅ Leitura enviada ao painel.");
  else if (r.equals(F("envio_erro"))) m = String(F("⚠️ Falha no envio: ")) + htmlEsc(apiUltimoMsg);
  else if (r.equals(F("cidade_ok"))) m = F("✅ Cidade salva. Vale a partir do próximo envio.");
  else if (r.equals(F("cidade_limpa"))) m = F("✅ Cidade removida.");
  else if (r.equals(F("coord_erro"))) m = F("⚠️ Coordenadas inválidas: latitude de -90 a 90 e longitude de -180 a 180.");
  else if (r.equals(F("hora_ok"))) m = F("✅ Fuso horário salvo.");
  else if (r.equals(F("fuso_erro"))) m = F("⚠️ Fuso horário inválido.");
  else if (r.equals(F("log_limpo"))) m = F("✅ Registro apagado.");
  else if (r.equals(F("senha_ok"))) m = F("✅ Senha alterada. Este navegador continua conectado; os outros precisam entrar com a senha nova.");
  else if (r.equals(F("senha_atual"))) m = F("⚠️ A senha atual não confere. Nada foi alterado.");
  else if (r.equals(F("senha_curta"))) m = F("⚠️ A nova senha precisa ter de 8 a 32 caracteres (letra com acento conta como 2).");
  else if (r.equals(F("senha_dif"))) m = F("⚠️ A nova senha e a repetição não são iguais.");
  else if (r.equals(F("senha_igual"))) m = F("⚠️ A nova senha é igual à atual.");
  else if (r.equals(F("senha_bloq"))) m = F("⚠️ Muitas tentativas erradas. Aguarde 1 minuto.");
  else if (r.equals(F("fw_ok"))) m = F("✅ Firmware atualizado: agora na versão " FIRMWARE_VERSAO ". Os ajustes, a senha e o WiFi continuam.");
  erro = m.startsWith(F("⚠️"));
  return m;
}

/** Redireciona (303) para a seção do formulário que gerou o código 'r' e registra o ajuste. */
void redireciona(const char* r) {
  const __FlashStringHelper* s = F("sensor");
  if (!strncmp_P(r, PSTR("painel"), 6) || !strncmp_P(r, PSTR("url"), 3) || !strncmp_P(r, PSTR("id_"), 3) ||
      !strncmp_P(r, PSTR("chave"), 5) || !strncmp_P(r, PSTR("envio"), 5) || !strncmp_P(r, PSTR("intervalo"), 9)) s = F("painel");
  else if (!strncmp_P(r, PSTR("cidade"), 6) || !strncmp_P(r, PSTR("coord"), 5)) s = F("cidade");
  else if (!strncmp_P(r, PSTR("hora"), 4) || !strncmp_P(r, PSTR("fuso"), 4)) s = F("hora");
  else if (!strncmp_P(r, PSTR("log"), 3)) s = F("log");
  else if (!strncmp_P(r, PSTR("senha"), 5)) s = F("sistema&a=seg");
  else if (!strncmp_P(r, PSTR("fw"), 2)) s = F("sistema&a=man");
  logAjuste(r);
  server.sendHeader(F("Location"), String(F("/config?s=")) + s + F("&r=") + r);
  server.send(303, "text/plain", "");
}

/** Começa uma página da /config: cabeçalhos, estilo, voltar, título e a mensagem de resultado. */
void cfgCabecalho(const String& titulo, const String& volta, const String& voltaTxt, const String& r) {
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=utf-8", "");
  server.sendContent(F("<!DOCTYPE html><html lang=\"pt-BR\"><head><meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">" FAVICON_LINK "<title>") + titulo + F("</title>"));
  server.sendContent_P(CFG_CSS);
  String h = F("</head><body><div class=\"wrap\"><a class=\"vol\" href=\"");
  h += volta;
  h += F("\"><b>‹</b>");
  h += voltaTxt;
  h += F("</a><h1>");
  h += titulo;
  h += F("</h1>");
  bool erro = false;
  String m = msgConfig(r, erro);
  if (m.length()) {
    h += erro ? F("<div class=\"msg err\">") : F("<div class=\"msg\">");
    h += m;
    h += F("</div>");
  }
  server.sendContent(h);
}

/** Termina a página: envia 'h', fecha o HTML e encerra a resposta. */
void cfgRodape(String& h) {
  h += F("</div></body></html>");
  server.sendContent(h);
  server.sendContent("");
}

/** Item do menu: ícone, nome, resumo e a seta. */
String itemMenu(const __FlashStringHelper* id, const __FlashStringHelper* ic, const __FlashStringHelper* cor,
                const __FlashStringHelper* nome, const String& resumo) {
  String s = F("<a class=\"it\" href=\"/config?s=");
  s += id;
  s += F("\"><span class=\"ic\" style=\"background:");
  s += cor;
  s += F("\">");
  s += ic;
  s += F("</span><span class=\"tx\">");
  s += nome;
  s += F("<small>");
  s += resumo;
  s += F("</small></span><span class=\"chev\">›</span></a>");
  return s;
}

/** Ajuste com sinal e uma casa ('−3,2°', '+5%'). */
String ajusteTxt(float v, uint8_t casas, const __FlashStringHelper* un) {
  String s = v > 0 ? String('+') : String();
  s += String(v, (unsigned int)casas);
  s.replace('.', ',');
  s += un;
  return s;
}

// ---- MENU ------------------------------------------------------------------------------------

/** Menu da /config em 3 grupos, com o resumo de cada seção. */
void cfgMenu(const String& r) {
  cfgCabecalho(F("Configurações"), F("/"), F("Início"), r);
  String h;
  h.reserve(1900);
  if (senhaPadraoEmUso()) {
    h = F("<div class=\"msg err\">⚠️ <b>");
    h += loginAtivo() ? F("A senha padrão ainda está em uso.</b> Quem conhecer a senha do código consegue entrar.")
                      : F("A configuração está sem senha.</b> Qualquer pessoa na rede consegue mudar os ajustes.");
    h += F(" <a href=\"/config?s=sistema&amp;a=seg\">Trocar agora ›</a></div>");
  }
  String rs;                            // resumos (um if por caso: ?: entre String e soma de String não compila)
  if (!sensorJaLeu) rs = F("⚠️ ainda sem leitura");
  else if (!sensorOk) rs = F("⚠️ sem leitura");
  else rs = String(F("DHT11 · ")) + String(tempC, 1) + F("° · ") + String(umidC, 0) + '%';
  if (ajusteT10) rs += String(F(" · ajuste ")) + ajusteTxt(ajusteT10 / 10.0f, 1, F("°"));
  String rp;
  if (!painelConfigurado()) rp = F("⚠️ não configurado");
  else {
    rp = String(F("a cada ")) + String(intervaloMin) + F(" min");
    if (!apiTentou) rp += F(" · nenhum envio ainda");
    else rp += String(F(" · enviado há ")) + tempoCurto((millis() - apiUltimoMs) / 1000UL) + (apiUltimoOk ? F(" ✅") : F(" ⚠️"));
  }
  String rc;
  if (!coordOk) rc = F("não definida (o painel mostra o ESP sem o tempo)");
  else {
    rc = cidadeNome.length() ? htmlEsc(cidadeNome) : String(F("coordenadas"));
    rc += String(F(" (")) + String(cidadeLat, 2) + F(", ") + String(cidadeLon, 2) + ')';
  }
  String rw;
  if (WiFi.status() == WL_CONNECTED) rw = htmlEsc(WiFi.SSID()) + F(" · sinal ") + String(qualidadeSinal(WiFi.RSSI())) + '%';
  else rw = F("⚠️ desconectado");
  int fh = fusoMin / 60;
  String rh = String(F("UTC")) + (fh >= 0 ? '+' : '-') + String(abs(fh));
  if (horarioVerao) rh += F(" +verão");
  rh += time(nullptr) > 100000 ? F(" · sincronizada") : F(" · sem sincronizar");
  String rsis;
  if (!loginAtivo()) rsis = F("v" FIRMWARE_VERSAO " · ⚠️ sem senha");
  else if (senhaPadraoEmUso()) rsis = F("v" FIRMWARE_VERSAO " · ⚠️ senha padrão");
  else rsis = String(F("v" FIRMWARE_VERSAO " · ligado há ")) + tempoCurto(millis() / 1000UL);
  String rl;
  if (!logCount) rl = F("nenhum evento ainda");
  else rl = String(logCount) + (logCount == 1 ? F(" evento") : F(" eventos")) + F(" · último há ") + tempoCurto((millis() - logUltimoMs) / 1000UL);
  h += F("<div class=\"grp\">");
  h += itemMenu(F("sensor"), F("🌡️"), F("#ff8a65"), F("Sensor"), rs);
  h += itemMenu(F("painel"), F("📡"), F("#ff7043"), F("Painel e envio"), rp);
  h += itemMenu(F("cidade"), F("📍"), F("#4fc3f7"), F("Cidade"), rc);
  h += F("</div><div class=\"grp\">");
  h += itemMenu(F("wifi"), F("📶"), F("#42a5f5"), F("WiFi"), rw);
  h += itemMenu(F("hora"), F("🕒"), F("#26a69a"), F("Data e hora"), rh);
  h += F("</div>");
  server.sendContent(h);
  h = F("<div class=\"grp\">");
  h += itemMenu(F("sistema"), F("⚙️"), F("#78909c"), F("Sistema"), rsis);
  h += itemMenu(F("log"), F("🧾"), F("#4db6ac"), F("Registro"), rl);
  h += F("</div><div class=\"grp\"><a class=\"it\" href=\"/sobre?de=config\"><span class=\"ic\" style=\"background:#4fc3f7\">ℹ️</span>"
         "<span class=\"tx\">Sobre<small>versão e links do projeto</small></span><span class=\"chev\">›</span></a></div>");
  if (loginAtivo()) h += F("<form method=\"POST\" action=\"/sair\"><button class=\"btn sec\" type=\"submit\">Sair (só neste navegador)</button></form>");
  h += F("<div class=\"pe\">Estação Sensor ESP-01S · v" FIRMWARE_VERSAO "</div>");
  cfgRodape(h);
}

// ---- SENSOR ----------------------------------------------------------------------------------

/** Seção Sensor: leitura lida, ajuste e resultado; nome do sensor e calibração. */
void cfgSensor(const String& r) {
  cfgCabecalho(F("Sensor"), F("/config"), F("Configurações"), r);
  String h = F("<div class=\"cap\">Leitura</div><div class=\"grp\">");
  h += linha(F("Sensor"), sensorOk ? String(F("<span class=\"est c\">✅ DHT11 · GPIO2</span>")) : String(F("<span class=\"est r\">⚠️ sem leitura</span>")));
  if (sensorJaLeu) {
    h += linhaSub(F("Temperatura"), String(F("lida ")) + String(tempLida, 1) + F("° · ajuste ") + ajusteTxt(ajusteT10 / 10.0f, 1, F("°")),
                  String(F("<b>")) + String(tempC, 1) + F(" °C</b>"));
    h += linhaSub(F("Umidade"), String(F("lida ")) + String(umidLida, 0) + F("% · ajuste ") + ajusteTxt(ajusteH, 0, F("%")),
                  String(F("<b>")) + String(umidC, 0) + F(" %</b>"));
  }
  h += linhaSub(F("Leituras"), String(F("a cada ")) + String(SENSOR_MS / 1000UL) + F(" s · média enviada ao painel"),
                String(nMedia) + F(" desde o último envio"));
  h += F("</div><form method=\"POST\" action=\"/sensor\"><div class=\"cap\">Identificação</div><div class=\"grp\">"
         "<div class=\"fld\"><label class=\"lb\">Nome deste sensor (aparece na página)</label><input name=\"nome\" maxlength=\"24\" value=\"");
  h += htmlEsc(nomeSensor);
  h += F("\"></div></div><div class=\"cap\">Calibração</div><div class=\"grp\">"
         "<label class=\"it\"><span class=\"tx\">Ajuste da temperatura<small>-10 a +10 °C</small></span>"
         "<input class=\"num\" type=\"number\" name=\"ajT\" min=\"-10\" max=\"10\" step=\"0.1\" value=\"");
  h += String(ajusteT10 / 10.0f, 1);
  h += F("\"></label><label class=\"it\"><span class=\"tx\">Ajuste da umidade<small>-20 a +20 %</small></span>"
         "<input class=\"num\" type=\"number\" name=\"ajH\" min=\"-20\" max=\"20\" step=\"1\" value=\"");
  h += String(ajusteH);
  h += F("\"></label></div><button class=\"btn\" type=\"submit\">Salvar ajustes</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">O DHT11 fica colado no ESP e no regulador, que esquentam: compare com um "
         "termômetro confiável, longe da placa, depois de 30 min ligado. O ajuste vale para a página, o registro e o painel.</div>");
  cfgRodape(h);
}

// ---- PAINEL E ENVIO --------------------------------------------------------------------------

/** Seção Painel e envio: estado, intervalo, URL, DEVICE_KEY, ID e o botão Enviar agora. */
void cfgPainel(const String& r) {
  cfgCabecalho(F("Painel e envio"), F("/config"), F("Configurações"), r);
  String h = F("<div class=\"cap\">Estado</div><div class=\"grp\">");
  if (!painelConfigurado()) h += linha(F("Último envio"), F("⚠️ preencha a URL e a DEVICE_KEY"));
  else if (!apiTentou) h += linha(F("Último envio"), F("nenhum ainda"));
  else {
    String v = String(apiUltimoOk ? F("✅ ") : F("⚠️ ")) + htmlEsc(apiUltimoMsg);
    if (apiUltimoDurMs) v += String(F(" · ")) + String(apiUltimoDurMs / 1000.0f, 1) + F(" s");
    v += String(F(" · há ")) + tempoCurto((millis() - apiUltimoMs) / 1000UL);
    h += linha(F("Último envio"), v);
  }
  long px = (long)(proxEnvio - millis());
  if (painelConfigurado()) h += linha(F("Próximo"), px > 0 ? String(String(F("em ")) + tempoCurto(px / 1000UL)) : String(F("agora")));
  h += linha(F("ID do dispositivo"), htmlEsc(idDispositivo()));
  h += F("</div><form method=\"POST\" action=\"/painel\"><div class=\"cap\">Envio</div><div class=\"grp\">"
         "<label class=\"it\"><span class=\"tx\">Intervalo</span><select name=\"intervalo\">");
  static const uint8_t IV[] = {5, 10, 15, 30, 60};
  for (uint8_t k = 0; k < sizeof(IV); k++) {
    h += F("<option value=\"");
    h += String(IV[k]);
    h += '"';
    if (IV[k] == intervaloMin) h += F(" selected");
    h += '>';
    h += String(IV[k]);
    h += F(" min</option>");
  }
  h += F("</select></label></div><div class=\"cap\">Servidor</div><div class=\"grp\">"
         "<div class=\"fld\"><label class=\"lb\">URL do painel</label><input name=\"url\" maxlength=\"120\" placeholder=\"https://SEU-APP.vercel.app/api/readings\" value=\"");
  h += htmlEsc(apiUrl);
  h += F("\"></div><div class=\"fld\"><label class=\"lb\">DEVICE_KEY</label><input name=\"chave\" type=\"password\" maxlength=\"64\" autocomplete=\"off\" placeholder=\"");
  h += deviceKey.length() ? F("•••••••• (salva; em branco mantém)") : F("chave do painel");
  h += F("\"></div><div class=\"fld\"><label class=\"lb\">ID do dispositivo (em branco: ");
  h += F("esp8266-");
  h += chipHex();
  h += F(")</label><input name=\"id\" maxlength=\"32\" value=\"");
  h += htmlEsc(apiDeviceId);
  h += F("\"></div></div><button class=\"btn\" type=\"submit\">Salvar</button></form>"
         "<form method=\"POST\" action=\"/enviar\"><button class=\"btn sec\" type=\"submit\">📤 Enviar agora</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">Mudar o ID faz o painel tratar este sensor como um dispositivo novo "
         "(o histórico antigo fica no ID anterior).</div>");
  cfgRodape(h);
}

// ---- CIDADE ----------------------------------------------------------------------------------

/** Seção Cidade: busca pelo nome (no navegador, pelo OpenStreetMap) ou latitude e longitude. */
void cfgCidade(const String& r) {
  cfgCabecalho(F("Cidade"), F("/config"), F("Configurações"), r);
  String h = F("<div class=\"cap\">Buscar pelo nome</div><div class=\"grp\"><div class=\"fld\">"
               "<div style=\"display:flex;gap:8px\"><input id=\"q\" placeholder=\"ex.: Franca, SP\" style=\"flex:1\" "
               "onkeydown=\"if(event.key==='Enter'){event.preventDefault();buscaCidade()}\">"
               "<button class=\"mini\" type=\"button\" onclick=\"buscaCidade()\">Buscar</button></div>"
               "<div class=\"res\" id=\"res\"></div></div></div>"
               "<form method=\"POST\" action=\"/cidade\"><div class=\"cap\">Cidade</div><div class=\"grp\">"
               "<div class=\"fld\"><label class=\"lb\">Nome</label><input id=\"cn\" name=\"cidade\" maxlength=\"40\" value=\"");
  h += htmlEsc(cidadeNome);
  h += F("\"></div><div class=\"fld\"><label class=\"lb\">Latitude</label><input id=\"la\" name=\"lat\" inputmode=\"decimal\" value=\"");
  if (coordOk) h += String(cidadeLat, 4);
  h += F("\"></div><div class=\"fld\"><label class=\"lb\">Longitude</label><input id=\"lo\" name=\"lon\" inputmode=\"decimal\" value=\"");
  if (coordOk) h += String(cidadeLon, 4);
  h += F("\"></div></div><button class=\"btn\" type=\"submit\">Salvar</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">Com as coordenadas, o painel mostra o tempo da cidade e o sensor aparece no "
         "mapa. Deixe a latitude e a longitude em branco e salve para remover a cidade.</div>");
  server.sendContent(h);
  server.sendContent_P(CIDADE_JS);
  h = "";
  cfgRodape(h);
}

// ---- WIFI ------------------------------------------------------------------------------------

/** Seção WiFi: dados da conexão, portal e apagar o WiFi. */
void cfgWiFi(const String& r) {
  cfgCabecalho(F("WiFi"), F("/config"), F("Configurações"), r);
  bool ok = WiFi.status() == WL_CONNECTED;
  String h = F("<div class=\"grp\">");
  h += linha(F("Rede"), ok ? htmlEsc(WiFi.SSID()) : String(F("⚠️ desconectado")));
  if (ok) {
    h += linha(F("Sinal"), String(qualidadeSinal(WiFi.RSSI())) + F("% · ") + String(WiFi.RSSI()) + F(" dBm"));
    h += linha(F("Canal"), String(WiFi.channel()));
  }
  h += linha(F("Nome na rede"), htmlEsc(WiFi.hostname()));
  h += linha(F("MAC"), WiFi.macAddress());
  h += F("</div>");
  if (ok) {                             // endereços de acesso, com botão de copiar (http não tem navigator.clipboard)
    h += F("<div class=\"cap\">Endereço de acesso</div><div class=\"grp\">");
    String end = String(F("http://")) + WiFi.localIP().toString();
    h += F("<div class=\"it\"><a class=\"tx\" style=\"word-break:break-all\" href=\"");
    h += end;
    h += F("\">");
    h += end;
    h += F("</a><button type=\"button\" class=\"mini\" onclick=\"copia(this)\">Copiar</button></div>");
    h += F("</div><div class=\"note\" style=\"margin-top:-8px\">O IP pode mudar quando o roteador reinicia. Para fixar, reserve-o no roteador.</div>"
           "<script>const copia=b=>{const t=document.createElement('textarea');t.value=b.previousElementSibling.textContent;"
           "document.body.appendChild(t);t.select();const ok=document.execCommand('copy');t.remove();b.textContent=ok?'Copiado':'Falhou'}</script>");
  }
  h += F("<form method=\"POST\" action=\"/portal\" onsubmit=\"return confirm('Abrir o portal do WiFi? O sensor sai da rede até você configurar (ou por 5 min).')\">"
         "<button class=\"btn sec\" type=\"submit\">Abrir o portal do WiFi</button></form>"
         "<form method=\"POST\" action=\"/reset-wifi\" onsubmit=\"return confirm('Apagar o WiFi salvo e reiniciar no portal?')\">"
         "<button class=\"btn red\" type=\"submit\">Apagar o WiFi e reiniciar</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">Sem acesso a esta página (roteador novo, por exemplo)? Aperte o botão da placa "
         "(RST) <b>2 vezes seguidas</b>: o sensor abre o portal na rede <b>" PORTAL_SSID "</b>, com a senha do EstacaoConfig.h.</div>");
  cfgRodape(h);
}

// ---- DATA E HORA -----------------------------------------------------------------------------

/** Seção Data e hora: hora atual, fuso (de hora em hora) e horário de verão. */
void cfgHora(const String& r) {
  cfgCabecalho(F("Data e hora"), F("/config"), F("Configurações"), r);
  String h = F("<div class=\"grp\">");
  time_t agora = time(nullptr);
  if (agora > 100000) {
    struct tm* ti = localtime(&agora);
    char b[24];
    snprintf(b, sizeof(b), "%02d/%02d/%04d %02d:%02d", (uint8_t)ti->tm_mday, (uint8_t)(ti->tm_mon + 1), (uint16_t)(ti->tm_year + 1900),
             (uint8_t)ti->tm_hour, (uint8_t)ti->tm_min);
    h += linha(F("Agora"), String(F("✅ ")) + b);
  } else {
    h += linha(F("Agora"), F("⚠️ sem sincronizar (precisa de internet)"));
  }
  h += linha(F("Servidor"), F(NTP_SERVIDOR_1));
  h += F("</div><form method=\"POST\" action=\"/hora\"><div class=\"grp\"><label class=\"it\"><span class=\"tx\">Fuso horário</span><select name=\"fuso\">");
  for (int f = -12; f <= 14; f++) {
    h += F("<option value=\"");
    h += String(f * 60);
    h += '"';
    if (f * 60 == fusoMin) h += F(" selected");
    h += F(">UTC");
    if (f != 0) { h += f > 0 ? '+' : '-'; h += String(abs(f)); }
    if (f == -3) h += F(" (Brasília)");
    else if (f == -4) h += F(" (Manaus)");
    else if (f == -5) h += F(" (Acre)");
    else if (f == -2) h += F(" (Noronha)");
    h += F("</option>");
  }
  h += F("</select></label><label class=\"it\"><span class=\"tx\">Horário de verão<small>+1 h</small></span>"
         "<input type=\"checkbox\" class=\"sw\" name=\"verao\" value=\"1\"");
  if (horarioVerao) h += F(" checked");
  h += F("></label></div><button class=\"btn\" type=\"submit\">Salvar</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">A hora serve para o registro de eventos. O painel usa a hora em que recebe cada leitura.</div>");
  cfgRodape(h);
}

// ---- SISTEMA (3 abas) ------------------------------------------------------------------------

/** Seção Sistema em 3 abas: Informações (?s=sistema), Segurança (&a=seg) e Manutenção (&a=man). */
void cfgSistema(const String& r) {
  String a = server.arg(F("a"));
  uint8_t aba = a.equals(F("seg")) ? 1 : (a.equals(F("man")) ? 2 : 0);
  cfgCabecalho(F("Sistema"), F("/config"), F("Configurações"), r);
  String h = F("<div class=\"abas\"><a href=\"/config?s=sistema\"");
  h += aba == 0 ? F(" class=\"on\">") : F(">");
  h += F("Informações</a><a href=\"/config?s=sistema&amp;a=seg\"");
  h += aba == 1 ? F(" class=\"on\">") : F(">");
  h += F("Segurança</a><a href=\"/config?s=sistema&amp;a=man\"");
  h += aba == 2 ? F(" class=\"on\">") : F(">");
  h += F("Manutenção</a></div>");
  server.sendContent(h);
  if (aba == 1) cfgSistemaSeg();
  else if (aba == 2) cfgSistemaMan();
  else cfgSistemaInfo();
  h = "";
  cfgRodape(h);
}

/** Aba Informações: funcionamento, memória e hardware. */
void cfgSistemaInfo() {
  uint32_t motivo = ESP.getResetInfoPtr()->reason;
  bool travou = motivo == REASON_WDT_RST || motivo == REASON_EXCEPTION_RST || motivo == REASON_SOFT_WDT_RST;
  String h = F("<div class=\"cap\">Funcionamento</div><div class=\"grp\">");
  h += linha(F("Tempo ligado"), tempoCurto(millis() / 1000UL));
  h += linha(F("Último reinício"), (travou ? String(F("⚠️ ")) : String(F("✅ "))) + htmlEsc(ESP.getResetReason()));
  h += linha(F("Sensor"), sensorOk ? String(F("✅ DHT11 lendo")) : String(F("⚠️ sem leitura")));
  h += F("</div><div class=\"cap\">Memória</div><div class=\"grp\">");
  uint32_t prog = ESP.getSketchSize(), livre = fwEspacoMax();
  h += linhaSub(F("Programa"), fmtBytes(livre) + F(" livres para atualizar"), fmtBytes(prog));
  h += linha(F("Memória livre"), String(ESP.getFreeHeap() / 1024.0f, 1) + F(" KB"));
  h += linha(F("Maior bloco livre"), String(ESP.getMaxFreeBlockSize() / 1024.0f, 1) + F(" KB"));
  h += linha(F("Fragmentação"), String(ESP.getHeapFragmentation()) + '%');
  h += F("</div><div class=\"cap\">Hardware e software</div><div class=\"grp\">");
  String chip = chipHex();
  chip.toUpperCase();
  h += linha(F("Placa"), F(PLACA_NOME));
  h += linha(F("Chip ID"), chip);
  uint32_t fr = ESP.getFlashChipRealSize(), fi = ESP.getFlashChipSize();
  if (fr == fi) h += linha(F("Flash"), String(F("✅ ")) + fmtBytes(fr));
  else h += linha(F("Flash"), String(F("⚠️ chip ")) + fmtBytes(fr) + F(" · IDE ") + fmtBytes(fi));
  h += linha(F("Firmware"), F(FIRMWARE_VERSAO));
  h += linha(F("Core ESP8266"), htmlEsc(ESP.getCoreVersion()));
  h += linha(F("Compilado em"), String(F(__DATE__)) + ' ' + F(__TIME__));
  h += F("</div>");
  server.sendContent(h);
}

/** Aba Segurança: situação da senha, troca da senha e desconectar todos. */
void cfgSistemaSeg() {
  String h = F("<div class=\"cap\">Senha da configuração</div><div class=\"grp\">");
  if (senhaPropria) h += linha(F("Situação"), F("<span class=\"est c\">🔒 Personalizada</span>"));
  else if (loginAtivo()) h += linha(F("Situação"), F("<span class=\"est b\">⚠️ Padrão do código</span>"));
  else h += linha(F("Situação"), F("<span class=\"est r\">⚠️ Sem senha</span>"));
  if (senhaPropria && senhaQuando > 0) {
    time_t t = senhaQuando;
    struct tm* ti = localtime(&t);
    char b[32];
    snprintf(b, sizeof(b), "%02d/%02d/%04d às %02d:%02d", (uint8_t)ti->tm_mday, (uint8_t)(ti->tm_mon + 1), (uint16_t)(ti->tm_year + 1900),
             (uint8_t)ti->tm_hour, (uint8_t)ti->tm_min);
    h += linha(F("Alterada em"), String(b));
  }
  h += F("</div><div class=\"cap\">Trocar a senha</div><form method=\"POST\" action=\"/senha\" id=\"fs\"><div class=\"grp\">"
         "<input type=\"text\" name=\"u\" value=\"admin\" autocomplete=\"username\" style=\"display:none\">");
  if (loginAtivo())
    h += F("<div class=\"fld\"><label class=\"lb\" for=\"sa\">Senha atual</label>"
           "<input class=\"pw\" type=\"password\" name=\"atual\" id=\"sa\" autocomplete=\"current-password\" required></div>");
  h += F("<div class=\"fld\"><label class=\"lb\" for=\"sn\">Nova senha</label>"
         "<input class=\"pw\" type=\"password\" name=\"nova\" id=\"sn\" minlength=\"8\" maxlength=\"32\" autocomplete=\"new-password\" required oninput=\"forca()\">"
         "<div class=\"forca\" id=\"sf\"><i></i><i></i><i></i><i></i></div>"
         "<div class=\"dica\" id=\"sd\">De 8 a 32 caracteres. Misture letras, números e símbolos.</div></div>"
         "<div class=\"fld\"><label class=\"lb\" for=\"sr\">Repita a nova senha</label>"
         "<input class=\"pw\" type=\"password\" name=\"nova2\" id=\"sr\" maxlength=\"32\" autocomplete=\"new-password\" required oninput=\"forca()\">"
         "<div class=\"dica\" id=\"sq\"></div></div>"
         "<label class=\"it\"><span class=\"tx\">Mostrar as senhas</span>"
         "<input type=\"checkbox\" class=\"sw\" onchange=\"mostrarSenhas(this.checked)\"></label></div>"
         "<button class=\"btn\" type=\"submit\" id=\"sb\" disabled>Salvar a nova senha</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">O ESP guarda só um código da senha (hash), nunca a senha. Esqueceu? Aperte o RST "
         "da placa 3 vezes seguidas (reset geral): a senha volta para a padrão do código.</div>");
  server.sendContent(h);
  server.sendContent_P(SENHA_JS);
  if (loginAtivo()) {
    h = F("<div class=\"cap\">Navegadores conectados</div>"
          "<form method=\"POST\" action=\"/sair-todos\" onsubmit=\"return confirm('Desconectar todos os navegadores?')\">"
          "<button class=\"btn sec\" type=\"submit\">Desconectar todos os navegadores</button></form>"
          "<div class=\"note\" style=\"margin-top:-8px\">Cada navegador fica conectado por ");
    h += String(LOGIN_DIAS);
    h += F(" dias.</div>");
    server.sendContent(h);
  }
}

/** Aba Manutenção: atualizar e baixar o firmware, backup, reiniciar e reset geral. */
void cfgSistemaMan() {
  uint32_t max = fwEspacoMax();
  String h = F("<div class=\"cap\">Atualizar o firmware</div><div class=\"grp\">");
  h += linha(F("Instalado"), F(PLACA_NOME " · <b>" FIRMWARE_VERSAO "</b>"));
  h += linhaSub(F("Espaço para atualizar"), F("tamanho máximo do arquivo"), fmtBytes(max));
  h += F("</div><script>const FW={c:'esp8266',p:'" PLACA_ID "',n:'" PLACA_NOME "',v:'" FIRMWARE_VERSAO "',max:");
  h += String(max);
  h += F("};</script>");
  server.sendContent(h);
  server.sendContent_P(FW_HTML);
  h = F("<div class=\"cap\">Firmware instalado</div><div class=\"grp\">");
  h += linha(F("Tamanho"), fmtBytes(ESP.getSketchSize()));
  h += linhaSub(F("Assinatura (MD5)"), F("confere com o arquivo baixado"),
                String(F("<span style=\"font-family:monospace;font-size:.76rem;word-break:break-all\">")) + fwMd5() + F("</span>"));
  h += F("</div><form method=\"GET\" action=\"/firmware.bin\"><button class=\"btn sec\" type=\"submit\">⬇️ Baixar o firmware instalado</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">Baixa <b>sensor-esp01-" FIRMWARE_VERSAO ".bin</b>, para guardar ou gravar em outro "
         "ESP-01S. Leva, em texto, as senhas padrão do EstacaoConfig.h: guarde com cuidado.</div>");
  server.sendContent(h);
  server.sendContent_P(BACKUP_HTML);
  server.sendContent_P(PSTR("<div class=\"cap\">Reiniciar</div>"
       "<form method=\"POST\" action=\"/reiniciar\" onsubmit=\"return confirm('Reiniciar o ESP agora?')\">"
       "<button class=\"btn sec\" type=\"submit\">Reiniciar o ESP</button></form>"
       "<div class=\"cap\">Reset geral</div>"
       "<form method=\"POST\" action=\"/reset-geral\" onsubmit=\"return confirm('Apagar o WiFi e TODOS os ajustes, voltar a senha para a padrão e reiniciar?')\">"
       "<button class=\"btn red\" type=\"submit\">Reset geral</button></form>"
       "<div class=\"note\" style=\"margin-top:-8px\">Apaga o WiFi e os ajustes e volta a senha para a padrão. Sem a página: aperte o "
       "RST da placa <b>3 vezes seguidas</b>.</div>"));
}

// ---- ROTEADOR DA /config ---------------------------------------------------------------------

/** GET /config: o menu, ou a seção pedida em ?s=. */
void paginaConfig() {
  if (!exigeLogin()) return;
  String s = server.arg(F("s"));
  String r = server.arg(F("r"));
  if (s.equals(F("sensor"))) cfgSensor(r);
  else if (s.equals(F("painel"))) cfgPainel(r);
  else if (s.equals(F("cidade"))) cfgCidade(r);
  else if (s.equals(F("wifi"))) cfgWiFi(r);
  else if (s.equals(F("hora"))) cfgHora(r);
  else if (s.equals(F("sistema"))) cfgSistema(r);
  else if (s.equals(F("log"))) cfgLog(r);
  else cfgMenu(r);
}
