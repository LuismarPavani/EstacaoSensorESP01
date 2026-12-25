/*
 * SERVIDOR WEB: UTILITÁRIOS, LOGIN DA /config E PÁGINAS PÚBLICAS (/, /json, /historico, /sobre)
 *
 * Login igual ao da Estação Meteorológica: senha padrão CONFIG_SENHA, trocável em Sistema →
 * Segurança (só o hash com sal vai para a EEPROM), cookie por LOGIN_DIAS dias, 5 erros = 1 min.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

// ---- UTILITÁRIOS ---------------------------------------------------------------------------

/** Escapa caracteres especiais para colocar texto com segurança dentro do HTML. */
String htmlEsc(const String& s) {
  String o;
  o.reserve(s.length() + 8);
  for (size_t k = 0; k < s.length(); k++) {
    char c = s[k];
    if (c == '&') o += F("&amp;");
    else if (c == '<') o += F("&lt;");
    else if (c == '>') o += F("&gt;");
    else if (c == '"') o += F("&quot;");
    else o += c;
  }
  return o;
}

/** Escapa aspas e barras para colocar texto dentro de uma string JSON. */
String jsonEscape(const String& s) {
  String o;
  o.reserve(s.length() + 4);
  for (size_t k = 0; k < s.length(); k++) {
    char c = s[k];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

/** Tira a porta e passa para minúsculas ('192.168.0.50:80' -> '192.168.0.50'). */
String semPorta(String h) {
  int p = h.indexOf(':');
  if (p >= 0) h = h.substring(0, p);
  h.toLowerCase();
  return h;
}

/** 'host:porta' de um endereço 'http://host:porta/caminho' (ou '' se não for um endereço). */
String hostDaUrl(const String& url) {
  int i = url.indexOf(F("://"));
  if (i < 0) return "";
  String r = url.substring(i + 3);
  int b = r.indexOf('/');
  if (b >= 0) r = r.substring(0, b);
  return r;
}

/** O endereço digitado no navegador (cabeçalho Host) é deste ESP? Barra o DNS rebinding. */
bool hostEhDesteEsp(const String& host) {
  if (host.length() == 0) return true;
  if (host == WiFi.localIP().toString()) return true;
  String nome = String(WiFi.hostname());
  nome.toLowerCase();
  return host == nome || host.startsWith(nome + '.');
}

/** true se o pedido veio da própria página do ESP (Origin ou Referer); sem eles, aceita (não é navegador). */
bool origemOk() {
  String host = server.hostHeader();
  bool ok = hostEhDesteEsp(semPorta(host));
  if (ok) {
    String origem = server.header(F("Origin"));
    String ref = server.header(F("Referer"));
    if (origem.length() > 0) ok = origem.startsWith(F("http://")) && hostDaUrl(origem).equalsIgnoreCase(host);
    else if (ref.length() > 0) ok = ref.startsWith(F("http://")) && hostDaUrl(ref).equalsIgnoreCase(host);
  }
  return ok;
}

/** Proteção contra CSRF, no início de cada POST: recusa (403) pedidos vindos de outro site. */
bool requisicaoSegura() {
  if (origemOk()) return true;
  server.send(403, "text/html; charset=utf-8",
              PSTR("<meta charset=\"utf-8\"><p>Pedido recusado: ele não veio da página deste sensor.</p>"));
  return false;
}

/** Bytes em KB ou MB. */
String fmtBytes(uint32_t b) {
  if (b >= 1048576UL) return String(b / 1048576.0f, 1) + F(" MB");
  return String(b / 1024UL) + F(" KB");
}

/** Tempo curto ('menos de 1 min', '12 min', '3 h 5 min', '2 d 4 h'). */
String tempoCurto(unsigned long s) {
  if (s < 60UL) return F("menos de 1 min");
  if (s < 3600UL) return String(s / 60UL) + F(" min");
  if (s < 86400UL) return String(s / 3600UL) + F(" h ") + String((s % 3600UL) / 60UL) + F(" min");
  return String(s / 86400UL) + F(" d ") + String((s % 86400UL) / 3600UL) + F(" h");
}

/** Qualidade do sinal de 0 a 100% pelo RSSI (dBm). */
int qualidadeSinal(int rssi) {
  if (rssi >= 0 || rssi <= -100) return 0;
  if (rssi >= -50) return 100;
  return 2 * (rssi + 100);
}

// ---- LOGIN DA /config ------------------------------------------------------------------------

/** true se há senha: a trocada pela página ou a CONFIG_SENHA (não vazia). */
bool loginAtivo() {
  return senhaPropria || strlen(CONFIG_SENHA) > 0;
}

/** true enquanto a senha não foi trocada pela página (o menu avisa). */
bool senhaPadraoEmUso() {
  return !senhaPropria;
}

/** SHA-256(sal + texto) em 'out' (32 bytes). */
void sha256Sal(const uint8_t* sal, size_t nSal, const uint8_t* txt, size_t nTxt, uint8_t* out) {
  br_sha256_context ctx;
  br_sha256_init(&ctx);
  br_sha256_update(&ctx, sal, nSal);
  br_sha256_update(&ctx, txt, nTxt);
  br_sha256_out(&ctx, out);
}

/** Valor do cookie de login (64 caracteres hexadecimais). */
String tokenSessao() {
  uint8_t out[32];
  if (senhaPropria) sha256Sal(sessaoSal, sizeof(sessaoSal), senhaHash, sizeof(senhaHash), out);
  else sha256Sal(sessaoSal, sizeof(sessaoSal), (const uint8_t*)CONFIG_SENHA, strlen(CONFIG_SENHA), out);
  char hex[65];
  for (uint8_t k = 0; k < 32; k++) snprintf(hex + k * 2, 3, "%02x", out[k]);
  return String(hex);
}

/** Compara dois textos sempre no mesmo tempo. */
bool comparaSeguro(const String& a, const String& b) {
  if (a.length() != b.length()) return false;
  uint8_t dif = 0;
  for (size_t k = 0; k < a.length(); k++) dif |= (uint8_t)(a[k] ^ b[k]);
  return dif == 0;
}

/** true se 's' é a senha em uso (a trocada ou, sem ela, a CONFIG_SENHA). */
bool senhaConfere(const String& s) {
  if (!senhaPropria) return strlen(CONFIG_SENHA) > 0 && comparaSeguro(s, String(CONFIG_SENHA));
  uint8_t h[32];
  sha256Sal(senhaSal, sizeof(senhaSal), (const uint8_t*)s.c_str(), s.length(), h);
  uint8_t dif = 0;
  for (uint8_t k = 0; k < sizeof(h); k++) dif |= (uint8_t)(h[k] ^ senhaHash[k]);
  return dif == 0;
}

/** Grava só o sal do login na EEPROM. */
void gravaSalSessao() {
  EEPROM.put(offsetof(Config, sessaoOk), (uint8_t)0xA5);
  EEPROM.put(offsetof(Config, sessaoSal), sessaoSal);
  EEPROM.commit();
}

/** Sorteia um sal novo para o login (desconecta todos os navegadores) e grava. */
void geraSalSessao() {
  for (uint8_t k = 0; k < sizeof(sessaoSal); k += 4) {
    uint32_t r = ESP.random();
    memcpy(sessaoSal + k, &r, 4);
  }
  sessaoSalOk = true;
  gravaSalSessao();
}

/** Grava só a senha trocada na EEPROM. */
void gravaSenha() {
  EEPROM.put(offsetof(Config, senhaOk), (uint8_t)(senhaPropria ? 0xA5 : 0));
  EEPROM.put(offsetof(Config, senhaSal), senhaSal);
  EEPROM.put(offsetof(Config, senhaHash), senhaHash);
  EEPROM.put(offsetof(Config, senhaQuando), senhaQuando);
  EEPROM.commit();
}

/** true se o navegador mandou o cookie de login válido (ou se não há senha). */
bool logado() {
  if (!loginAtivo()) return true;
  if (!sessaoSalOk) return false;
  String c = server.header(F("Cookie"));
  int i = c.indexOf(F("ws_sessao="));
  if (i < 0) return false;
  String v = c.substring(i + 10);
  int f = v.indexOf(';');
  if (f >= 0) v = v.substring(0, f);
  v.trim();
  return comparaSeguro(v, tokenSessao());
}

/** No início das páginas protegidas: sem login, manda para /login e devolve false. */
bool exigeLogin() {
  if (logado()) return true;
  server.sendHeader(F("Location"), F("/login"));
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.send(303, "text/plain", "");
  return false;
}

/** Cabeçalho do cookie de login. Chame antes de responder. */
void enviaCookieLogin() {
  server.sendHeader(F("Set-Cookie"), F("ws_sessao=") + tokenSessao() + F("; Max-Age=") + String((unsigned long)LOGIN_DIAS * 86400UL) +
                                  F("; Path=/; HttpOnly; SameSite=Lax"));
}

/** GET /login: o campo de senha (já logado: vai para a /config). */
void paginaLogin() {
  if (logado()) {
    server.sendHeader(F("Location"), F("/config"));
    server.send(303, "text/plain", "");
    return;
  }
  String r = server.arg(F("r"));
  cfgCabecalho(F("Entrar"), F("/"), F("Início"), String());
  String h;
  if (r.equals(F("erro"))) h = F("<div class=\"msg err\">⚠️ Senha incorreta.</div>");
  else if (r.equals(F("bloq"))) h = F("<div class=\"msg err\">⚠️ Muitas tentativas erradas. Aguarde 1 minuto.</div>");
  else if (r.equals(F("sair"))) h = F("<div class=\"msg\">✅ Você saiu da configuração neste navegador.</div>");
  else if (r.equals(F("todos"))) h = F("<div class=\"msg\">✅ Todos os navegadores foram desconectados.</div>");
  h += F("<form method=\"POST\" action=\"/login\"><div class=\"grp\">"
         "<input type=\"text\" name=\"u\" value=\"admin\" autocomplete=\"username\" style=\"display:none\">"
         "<div class=\"fld\"><label class=\"lb\">Senha da configuração</label>"
         "<input name=\"senha\" type=\"password\" autocomplete=\"current-password\" autofocus required></div></div>"
         "<button class=\"btn\" type=\"submit\">Entrar</button></form>"
         "<div class=\"note\" style=\"margin-top:-8px\">Este navegador fica conectado por ");
  h += String(LOGIN_DIAS);
  h += F(" dias.<br><br><b>Esqueceu a senha?</b> Se nunca foi trocada, é a CONFIG_SENHA do EstacaoConfig.h. Se foi trocada, "
         "aperte o botão da placa (RST) <b>3 vezes seguidas</b>: o reset geral volta a senha para a padrão, mas apaga também o WiFi "
         "e os ajustes.</div>");
  cfgRodape(h);
}

/** POST /login: confere a senha e grava o cookie. 5 erros seguidos = 1 min de espera. */
void handleLogin() {
  if (!requisicaoSegura()) return;
  unsigned long ms = millis();
  if (loginFalhas >= 5 && (long)(ms - loginLiberaEm) < 0) {
    server.sendHeader(F("Location"), F("/login?r=bloq"));
    server.send(303, "text/plain", "");
    return;
  }
  if (!loginAtivo() || !senhaConfere(server.arg(F("senha")))) {
    if (loginFalhas < 255) loginFalhas++;
    if (loginFalhas >= 5) loginLiberaEm = ms + 60000UL;
    logEvento(F("Login: senha errada (") + server.client().remoteIP().toString() + ')');
    server.sendHeader(F("Location"), F("/login?r=erro"));
    server.send(303, "text/plain", "");
    return;
  }
  loginFalhas = 0;
  logEvento(F("Login na /config (") + server.client().remoteIP().toString() + ')');
  if (!sessaoSalOk) geraSalSessao();
  enviaCookieLogin();
  server.sendHeader(F("Location"), F("/config"));
  server.send(303, "text/plain", "");
}

/** POST /senha (Sistema → Segurança): troca a senha (atual, nova de 8 a 32 bytes, repetição). */
void handleSenha() {
  if (!requisicaoSegura()) return;
  if (!exigeLogin()) return;
  String ip = server.client().remoteIP().toString();
  if (loginAtivo()) {
    unsigned long ms = millis();
    if (loginFalhas >= 5 && (long)(ms - loginLiberaEm) < 0) { redireciona("senha_bloq"); return; }
    if (!senhaConfere(server.arg(F("atual")))) {
      if (loginFalhas < 255) loginFalhas++;
      if (loginFalhas >= 5) loginLiberaEm = ms + 60000UL;
      logEvento(F("Senha: a atual veio errada (") + ip + ')');
      redireciona("senha_atual");
      return;
    }
    loginFalhas = 0;
  }
  String nova = server.arg(F("nova"));
  if (nova.length() < 8 || nova.length() > 32) { redireciona("senha_curta"); return; }
  if (!nova.equals(server.arg(F("nova2")))) { redireciona("senha_dif"); return; }
  if (senhaConfere(nova)) { redireciona("senha_igual"); return; }
  for (uint8_t k = 0; k < sizeof(senhaSal); k += 4) {
    uint32_t r = ESP.random();
    memcpy(senhaSal + k, &r, 4);
  }
  sha256Sal(senhaSal, sizeof(senhaSal), (const uint8_t*)nova.c_str(), nova.length(), senhaHash);
  senhaPropria = true;
  time_t agora = time(nullptr);
  senhaQuando = (agora > 100000) ? (int32_t)agora : 0;
  gravaSenha();
  if (!sessaoSalOk) geraSalSessao();
  logEvento(F("Senha da /config trocada (") + ip + ')');
  enviaCookieLogin();
  redireciona("senha_ok");
}

/** POST /sair: sai só neste navegador. */
void handleSair() {
  if (!requisicaoSegura()) return;
  server.sendHeader(F("Set-Cookie"), F("ws_sessao=; Max-Age=0; Path=/; HttpOnly; SameSite=Lax"));
  server.sendHeader(F("Location"), F("/login?r=sair"));
  server.send(303, "text/plain", "");
}

/** POST /sair-todos: troca o sal do login (desconecta todos os navegadores). */
void handleSairTodos() {
  if (!requisicaoSegura()) return;
  if (!exigeLogin()) return;
  geraSalSessao();
  server.sendHeader(F("Set-Cookie"), F("ws_sessao=; Max-Age=0; Path=/; HttpOnly; SameSite=Lax"));
  server.sendHeader(F("Location"), F("/login?r=todos"));
  server.send(303, "text/plain", "");
}

// ---- PÁGINAS PÚBLICAS ------------------------------------------------------------------------

/** GET /: página principal (estilo e HTML na flash; os números chegam por /json). */
void paginaInicial() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=utf-8", "");
  server.sendContent(F("<!DOCTYPE html><html lang=\"pt-BR\"><head><meta charset=\"utf-8\">"
                     "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">" FAVICON_LINK "<title>Sensor</title>"));
  server.sendContent_P(CFG_CSS);
  server.sendContent(F("</head><body><div class=\"wrap\">"));
  server.sendContent_P(PAGE_HOME);
  server.sendContent(F("</div></body></html>"));
  server.sendContent("");
}

/**
 * GET /json: estado atual. pa = painel (0 não configurado, 1 ok, 2 falhou, 3 nenhum envio ainda),
 * ph = segundos desde o último envio, px = segundos até o próximo.
 */
void paginaJson() {
  unsigned long ms = millis();
  uint8_t pa = !painelConfigurado() ? 0 : (!apiTentou ? 3 : (apiUltimoOk ? 1 : 2));
  long px = (long)(proxEnvio - ms);
  String j;
  j.reserve(360);
  j = F("{\"n\":\"");
  j += jsonEscape(nomeSensor);
  j += F("\",\"id\":\"");
  j += jsonEscape(idDispositivo());
  j += F("\",\"ip\":\"");
  j += WiFi.localIP().toString();
  j += F("\",\"ok\":");
  j += sensorOk ? F("true") : F("false");
  j += F(",\"lido\":");
  j += sensorJaLeu ? F("true") : F("false");
  j += F(",\"t\":");
  j += sensorJaLeu ? String(tempC, 1) : String(F("null"));
  j += F(",\"h\":");
  j += sensorJaLeu ? String(umidC, 0) : String(F("null"));
  int rssi = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -100;
  j += F(",\"r\":");
  j += String(rssi);
  j += F(",\"q\":");
  j += String(qualidadeSinal(rssi));
  j += F(",\"pa\":");
  j += String(pa);
  j += F(",\"ph\":");
  j += String(apiTentou ? (ms - apiUltimoMs) / 1000UL : 0UL);
  j += F(",\"pm\":\"");
  j += jsonEscape(apiUltimoMsg);
  j += F("\",\"px\":");
  j += String(px > 0 ? px / 1000L : 0L);
  j += F(",\"u\":");
  j += String(ms / 1000UL);
  j += F(",\"v\":\"" FIRMWARE_VERSAO "\"}");
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.send(200, "application/json", j);
}

/** GET /historico: 12 h de 5 em 5 min, do mais antigo ao mais novo ({"t":[245,null,...],"h":[...]}). */
void paginaHistorico() {
  // "ha": segundos desde o último ponto, para o navegador calcular os horários
  long falta = (long)(proxHist - millis());
  if (falta < 0) falta = 0;
  String t = F("{\"iv\":300,\"ha\":");
  t += String(300 - falta / 1000);
  t += F(",\"t\":[");
  String h = F("],\"h\":[");
  for (uint8_t k = 0; k < histCount; k++) {
    uint8_t i = (histHead + HIST_N - histCount + k) % HIST_N;
    if (k) { t += ','; h += ','; }
    if (histT[i] == HIST_VAZIO) t += F("null"); else t += String(histT[i]);
    if (histH[i] == 255) h += F("null"); else h += String(histH[i]);
  }
  t += h;
  t += F("]}");
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.send(200, "application/json", t);
}

/** GET /favicon.svg e /favicon.ico: o ícone da aba (público). O navegador guarda por 30 dias. */
void handleFavicon() {
  server.sendHeader(F("Cache-Control"), F("public, max-age=2592000"));
  server.send_P(200, PSTR("image/svg+xml"), FAVICON_SVG);
}

/** GET /sobre: versão, placa e links (pública). */
void paginaSobre() {
  cfgCabecalho(F("Sobre"), server.arg(F("de")).equals(F("config")) ? String(F("/config")) : String(F("/")),
               server.arg(F("de")).equals(F("config")) ? String(F("Configurações")) : String(F("Início")), String());
  String h = F("<div class=\"cap\">Este aparelho</div><div class=\"grp\">");
  h += linha(F("Firmware"), F("v" FIRMWARE_VERSAO));
  h += linha(F("Placa"), F(PLACA_NOME));
  h += linha(F("Ligado há"), tempoCurto(millis() / 1000UL));
  h += F("</div>");
  server.sendContent(h);
  server.sendContent_P(SOBRE_HTML);
  h = F("<div class=\"pe\">Estação Sensor ESP-01S · v" FIRMWARE_VERSAO "</div>");
  cfgRodape(h);
}
