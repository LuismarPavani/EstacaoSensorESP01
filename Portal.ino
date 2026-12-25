/*
 * PORTAL DO WIFI (substitui o WiFiManager): rede própria + DNS cativo, usando o mesmo servidor web.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** Apaga o WiFi salvo na flash. */
void apagaWiFi() {
  WiFi.persistent(true);
  WiFi.disconnect(true);
  WiFi.persistent(false);
}

/** Canal da rede salva; sem ela, o da rede mais forte. Abrir o portal nele evita a troca de canal ao conectar. */
int canalDoRoteador(const String& salva) {
  int n = WiFi.scanNetworks(), canal = 1, melhor = -1000;
  for (int i = 0; i < n; i++) {
    if (salva.length() && WiFi.SSID(i) == salva) { canal = WiFi.channel(i); break; }
    if (WiFi.RSSI(i) > melhor) { melhor = WiFi.RSSI(i); canal = WiFi.channel(i); }
  }
  WiFi.scanDelete();
  return canal;
}

/** Página do portal: redes encontradas e formulário de nome e senha. */
void paginaPortal(ESP8266WebServer& web) {
  String h;
  h.reserve(2048);
  h = F("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>WiFi</title>"
        "<style>body{font-family:sans-serif;max-width:420px;margin:auto;padding:16px}"
        "input,button{box-sizing:border-box;width:100%;padding:10px;margin:6px 0;font-size:1rem}</style>"
        "<h2>Configurar WiFi</h2><form method=post action=/salvar>"
        "<input id=s name=s placeholder='Nome da rede' maxlength=32 required>"
        "<input id=p name=p type=password placeholder='Senha' maxlength=64>"
        "<button>Salvar e conectar</button></form>"
        "<p id=a hidden><b>Atenção:</b> essa rede está em outro canal. Se a janela fechar ao salvar, reconecte em "
        PORTAL_SSID " e abra 192.168.4.1</p><p>Toque em uma rede:</p>");
  int n = WiFi.scanNetworks();
  int ordem[30];                        // do sinal mais forte para o mais fraco
  int q = n > 30 ? 30 : n;
  for (int i = 0; i < q; i++) {
    int k = i;
    while (k > 0 && WiFi.RSSI(ordem[k - 1]) < WiFi.RSSI(i)) { ordem[k] = ordem[k - 1]; k--; }
    ordem[k] = i;
  }
  for (int i = 0; i < q && i < 15; i++) {
    int r = ordem[i];
    int pct = qualidadeSinal(WiFi.RSSI(r));
    h += F("<button type=button onclick=\"s.value=this.firstChild.textContent;a.hidden=!this.dataset.o;p.focus()\"");
    if (WiFi.channel(r) != wifi_get_channel()) h += F(" data-o=1");
    h += F("><span>");
    h += htmlEsc(WiFi.SSID(r));
    h += F("</span> <small>");
    h += String(pct);
    h += F("% <meter max=100 low=40 high=70 optimum=100 value=");
    h += String(pct);
    h += F("></meter></small></button>");
  }
  if (n <= 0) h += F("<p>Nenhuma rede encontrada.");
  WiFi.scanDelete();
  h += F("<p><a href=/>Buscar redes de novo</a>");
  web.send(200, "text/html", h);
}

/** Abre o portal (rede PORTAL_SSID) por até PORTAL_TEMPO_S e reinicia ao terminar. */
void abrePortal() {
  zeraResets();
  Serial.println(F("Portal do WiFi aberto: rede " PORTAL_SSID));
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_AP_STA);
  String salva = WiFi.SSID();           // lê antes do disconnect, que limpa o valor na RAM
  WiFi.disconnect();                    // STA parada: tentando conectar, a busca de redes falha (não apaga o salvo)
  WiFi.softAP(PORTAL_SSID, PORTAL_SENHA, canalDoRoteador(salva));
  DNSServer dns;
  dns.start(53, "*", WiFi.softAPIP());

  ESP8266WebServer web(80);             // servidor só do portal (o principal tem outras rotas)
  bool salvou = false, mostrouIp = false, reiniciar = false;
  unsigned long t0 = millis(), tSalvo = 0;

  // situação depois de salvar: conectando (recarrega sozinha), erro ou o IP com os botões
  auto situacao = [&]() {
    String h = F("<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
                 "<style>body{font-family:sans-serif;max-width:420px;margin:auto;padding:16px;text-align:center}"
                 "button{width:100%;padding:12px;margin:6px 0;font-size:1rem}b{font-size:1.4rem}</style>");
    if (WiFi.status() == WL_CONNECTED) {
      if (!mostrouIp) { mostrouIp = true; t0 = millis(); }   // prazo novo para ler e copiar
      h += F("<h2>Conectado!</h2><p>Endereço do sensor:<p><b id=u>http://");
      h += WiFi.localIP().toString();
      h += F("</b><button onclick=\"const t=document.createElement('textarea');t.value=u.textContent;document.body.appendChild(t);"
             "t.select();this.textContent=document.execCommand('copy')?'Copiado':'Copie o texto acima';t.remove()\">Copiar endereço</button>"
             "<form method=post action=/reiniciar><button>Reiniciar o sensor</button></form>"
             "<p>Copie o endereço, toque em reiniciar e volte para a sua rede WiFi.");
    } else if (millis() - tSalvo < 20000UL) {
      h += F("<meta http-equiv=refresh content=3><h2>Conectando...</h2><p>Se esta tela não atualizar, "
             "reconecte-se à rede " PORTAL_SSID " e abra 192.168.4.1");
    } else {
      h += F("<h2>Não conectou</h2><p>Confira o nome e a senha.<p><a href=/nova>Tentar de novo</a>");
    }
    web.send(200, "text/html", h);
  };
  auto inicio = [&]() { if (salvou) situacao(); else paginaPortal(web); };

  web.on("/salvar", HTTP_POST, [&]() {
    String s = web.arg("s");
    if (s.length() == 0) { paginaPortal(web); return; }
    WiFi.persistent(true);
    WiFi.begin(s, web.arg("p"));
    WiFi.persistent(false);
    salvou = true;
    tSalvo = millis();
    web.sendHeader(F("Location"), F("/"));
    web.send(303);
  });
  web.on("/nova", [&]() { salvou = false; WiFi.disconnect(); paginaPortal(web); });
  web.on("/reiniciar", HTTP_POST, [&]() {
    web.send(200, "text/html", F("<meta charset=utf-8>Reiniciando... Volte para a sua rede WiFi."));
    reiniciar = true;
  });
  web.onNotFound(inicio);               // portal cativo: qualquer endereço cai aqui
  web.begin();

  t0 = millis();
  while (!reiniciar && millis() - t0 < PORTAL_TEMPO_S * 1000UL) {
    dns.processNextRequest();
    web.handleClient();
    delay(2);
  }
  delay(1500);
  ESP.restart();
}
