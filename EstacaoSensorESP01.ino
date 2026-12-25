/*
 * ESTAÇÃO SENSOR ESP-01S: leitura extra de temperatura e umidade para o painel web
 *
 * Módulo "ESP-01/01S DHT11": ESP-01S (1 MB de flash) com DHT11 no GPIO2. Sem display, sem LED de
 * status e sem botão para o programa (o botão da placa é o RST). Lê o sensor a cada 10 s e envia a
 * média ao painel (mesma API e mesmo device_id 'esp8266-<chip>' da Estação Meteorológica). Página
 * local, /config com login, atualização do firmware pelo navegador, backup e registro de eventos.
 *
 * RST apertado 2 vezes seguidas: abre o portal do WiFi. 3 vezes seguidas: reset geral.
 *
 * Arduino IDE: placa "Generic ESP8266 Module", Flash Size "1MB (FS:none OTA:~502KB)".
 * Licença MIT. Projeto irmão da Estação Meteorológica ESP8266 (github.com/LuismarPavani).
 *
 * Abas: esta (includes, tipos, globais, protótipos, páginas na flash, setup e loop), Config
 * (EEPROM), Sensor, Painel, Web (utilitários, login e página principal), WebConfig (/config),
 * WebAcoes (POSTs e backup), Atualizacao (firmware pelo navegador) e Registro. A IDE junta esta aba e
 * depois as outras em ordem alfabética: globais, tipos e tabelas novas ficam aqui; nas abas, funções.
 */

// ==========================================================================================
//  1. BIBLIOTECAS
// ==========================================================================================
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <EEPROM.h>
#include <Updater.h>                    // atualização pelo navegador (/config → Sistema → Manutenção)
#include <Ticker.h>                     // fim da janela do RST seguido
#include <DNSServer.h>                  // portal do WiFi (Portal.ino)
#include <DHT.h>                        // DHT sensor library (Adafruit)
#include <bearssl/bearssl.h>            // SHA-256 do login
#include <time.h>

#include "EstacaoConfig.h"

#if OTA_IDE
#include <ArduinoOTA.h>
#endif

// ==========================================================================================
//  2. CONSTANTES INTERNAS
// ==========================================================================================
#define CFG_MAGIC        0x45533031UL   // "ES01": marca da área de ajustes na EEPROM
#define RTC_MAGIC        0x52535431UL   // marca da contagem de RST na memória RTC
#define RTC_BLOCO        32             // a memória RTC até o bloco 31 (128 bytes) é do OTA (eboot)
#define HIST_N           144            // histórico: 144 pontos de 5 min = 12 h
#define HIST_MS          300000UL
#define HIST_VAZIO       INT16_MIN
#define RETRY_MS         120000UL       // envio que falhou: tenta de novo em 2 min

// Marca do firmware (veja Atualizacao.ino): o .bin deste projeto só é aceito por um ESP-01S
#define PLACA_ID         "esp01"
#define PLACA_NOME       "ESP-01S + DHT11"
#define FW_MARCA_DADOS   "chip=esp8266|placa=" PLACA_ID "|"
#define FW_MARCA_PREFIXO 13             // tamanho de "@@ESTACAO-FW|"

// ==========================================================================================
//  3. TIPOS
// ==========================================================================================

// Ajustes gravados na EEPROM (campos novos sempre no fim)
struct Config {
  uint32_t magic;
  char nome[25];                        // nome deste sensor (página e registro)
  uint8_t intervalo;                    // envio ao painel, em minutos
  int16_t ajusteT10;                    // calibração da temperatura, em décimos de °C
  int8_t ajusteH;                       // calibração da umidade, em %
  char apiUrl[121];
  char deviceKey[65];
  char deviceId[33];                    // vazio = 'esp8266-<chip>'
  char cidade[41];
  uint8_t coordOk;                      // 0xA5 = coordenadas salvas
  float lat;
  float lon;
  int16_t fuso;                         // minutos em relação ao UTC
  uint8_t verao;                        // 1 = horário de verão
  uint8_t sessaoOk;                     // 0xA5 = sal do login salvo (gravado à parte)
  uint8_t sessaoSal[16];
  uint8_t senhaOk;                      // 0xA5 = senha trocada pela página (gravada à parte)
  uint8_t senhaSal[16];
  uint8_t senhaHash[32];                // SHA-256(senhaSal + senha): a senha nunca é gravada
  int32_t senhaQuando;
};

// Contagem de RST seguidos, na memória RTC (não apaga no reset; apaga ao tirar a energia)
struct ResetRtc {
  uint32_t magic;
  uint32_t n;
};

// Uma linha do registro de eventos (48 bytes)
struct LogEntrada {
  int32_t quando;                       // hora da internet (> 0) ou -(segundos desde o boot) - 1
  char txt[44];
};
#define LOG_LINHAS (LOG_BYTES / sizeof(LogEntrada))

// Estado do envio de um firmware pelo navegador
enum { FW_PARADO = 0, FW_RECEBENDO = 1, FW_RECUSADO = 2, FW_ERRO = 3, FW_OK = 4 };
struct FwEnvio {
  uint8_t estado;
  uint8_t updErro;
  uint8_t pctSerial;
  bool capturando;
  bool marcaFim;
  bool gz;                              // arquivo .gz (marca conferida no navegador)
  uint8_t marcaLen;
  uint8_t anelPos;
  uint8_t anel[FW_MARCA_PREFIXO];
  char marca[64];
  uint32_t total;
  uint32_t recebido;
  const __FlashStringHelper* erro;
};

// ==========================================================================================
//  4. OBJETOS E VARIÁVEIS DE ESTADO
// ==========================================================================================
ESP8266WebServer server(80);
DHT dht(PIN_DHT, DHT_MODELO);
Ticker tickerResets;

// ---- Ajustes (carregados da EEPROM) -------------------------------------------------------
String nomeSensor = NOME_PADRAO;
uint8_t intervaloMin = INTERVALO_PADRAO_MIN;
int16_t ajusteT10 = 0;
int8_t ajusteH = 0;
String apiUrl = API_URL_PADRAO;
String deviceKey = DEVICE_KEY_PADRAO;
String apiDeviceId = "";
String cidadeNome = "";
bool coordOk = false;
float cidadeLat = 0, cidadeLon = 0;
int16_t fusoMin = FUSO_PADRAO_MIN;
bool horarioVerao = false;

// ---- Sensor --------------------------------------------------------------------------------
float tempLida = NAN, umidLida = NAN;   // última leitura sem a calibração
float tempC = 0, umidC = 0;             // última leitura boa, já calibrada
bool sensorOk = false;                  // false até a 1ª leitura e depois de 3 falhas seguidas
bool sensorJaLeu = false;
uint8_t sensorFalhas = 0;
float somaT = 0, somaH = 0;             // média desde o último envio bem-sucedido
uint16_t nMedia = 0;
unsigned long proxSensor = 0;

// ---- Histórico de 12 h (RAM) --------------------------------------------------------------
int16_t histT[HIST_N];                  // °C x10 (HIST_VAZIO = sem leitura)
uint8_t histH[HIST_N];                  // % (255 = sem leitura)
uint8_t histHead = 0, histCount = 0;
unsigned long proxHist = 30000UL;

// ---- Painel --------------------------------------------------------------------------------
bool apiTentou = false, apiUltimoOk = false;
unsigned long apiUltimoMs = 0, apiUltimoDurMs = 0;
unsigned long proxEnvio = 60000UL;      // 1º envio 1 min depois de ligar (já com algumas leituras)
String apiUltimoMsg = "";

// ---- Rede ----------------------------------------------------------------------------------
bool wifiEstava = false;
unsigned long proxRede = 0;
bool otaIniciado = false;

// ---- Login ---------------------------------------------------------------------------------
uint8_t sessaoSal[16];
bool sessaoSalOk = false;
bool senhaPropria = false;
uint8_t senhaSal[16];
uint8_t senhaHash[32];
int32_t senhaQuando = 0;
uint8_t loginFalhas = 0;
unsigned long loginLiberaEm = 0;

// ---- Registro de eventos -------------------------------------------------------------------
LogEntrada logBuf[LOG_LINHAS];
uint8_t logHead = 0, logCount = 0;
unsigned long logUltimoMs = 0;

// ---- Atualização do firmware ---------------------------------------------------------------
static const char FW_MARCA[] PROGMEM = "@@ESTACAO-FW|" FW_MARCA_DADOS "versao=" FIRMWARE_VERSAO "@@";
FwEnvio fw;

// ---- Ícone da aba (o mesmo do painel e do ESP8266 principal, em SVG) -----------------------
static const char FAVICON_SVG[] PROGMEM = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'><defs>"
  "<linearGradient id='g' x1='0' y1='0' x2='1' y2='1'><stop offset='0' stop-color='#1c5aa6'/><stop offset='1' stop-color='#2f8ad6'/>"
  "</linearGradient></defs><rect width='64' height='64' rx='14' fill='url(#g)'/><circle cx='41' cy='22' r='10' fill='#fdd462'/>"
  "<path d='M19 49a8 8 0 0 1-1-15.9A11 11 0 0 1 39 29a8 8 0 0 1 8 8a6 6 0 0 1-1 12Z' fill='#fff'/></svg>";
#define FAVICON_LINK "<link rel=\"icon\" type=\"image/svg+xml\" href=\"/favicon.svg\">"

// ==========================================================================================
//  5. PROTÓTIPOS
// ==========================================================================================
// Config
void carregaConfig();
void salvaConfig();
void limpaConfig();
void aplicaFuso();
bool intervaloValido(int m);
// Sensor
void leSensor(unsigned long ms);
void guardaHistorico(unsigned long ms);
void zeraMedia();
// Painel
String idDispositivo();
String montaPayload();
bool painelConfigurado();
bool enviaPainel();
// Rede, boot e RST
uint8_t contaResets();
void zeraResets();
void abrePortal();
void paginaPortal(ESP8266WebServer& web);
int canalDoRoteador(const String& salva);
void apagaWiFi();
void conectaWiFiBoot();
void verificaRede(unsigned long ms);
void iniciaOta();
void iniciaServidorWeb();
// Web: utilitários
String htmlEsc(const String& s);
String jsonEscape(const String& s);
String semPorta(String h);
String hostDaUrl(const String& url);
bool hostEhDesteEsp(const String& host);
bool origemOk();
bool requisicaoSegura();
String fmtBytes(uint32_t b);
String tempoCurto(unsigned long s);
int qualidadeSinal(int rssi);
String chipHex();
// Web: login
bool loginAtivo();
bool senhaPadraoEmUso();
void sha256Sal(const uint8_t* sal, size_t nSal, const uint8_t* txt, size_t nTxt, uint8_t* out);
String tokenSessao();
bool comparaSeguro(const String& a, const String& b);
bool senhaConfere(const String& s);
void geraSalSessao();
void gravaSalSessao();
void gravaSenha();
bool logado();
bool exigeLogin();
void enviaCookieLogin();
void paginaLogin();
void handleLogin();
void handleSenha();
void handleSair();
void handleSairTodos();
// Web: páginas públicas
void paginaInicial();
void paginaJson();
void paginaHistorico();
void paginaSobre();
// /config
String linha(const __FlashStringHelper* k, const String& v);
String linhaSub(const __FlashStringHelper* k, const String& sub, const String& v);
String itemMenu(const __FlashStringHelper* id, const __FlashStringHelper* ic, const __FlashStringHelper* cor,
                const __FlashStringHelper* nome, const String& resumo);
String ajusteTxt(float v, uint8_t casas, const __FlashStringHelper* un);
String msgConfig(const String& r, bool& erro);
void redireciona(const char* r);
void cfgCabecalho(const String& titulo, const String& volta, const String& voltaTxt, const String& r);
void cfgRodape(String& h);
void cfgMenu(const String& r);
void cfgSensor(const String& r);
void cfgPainel(const String& r);
void cfgCidade(const String& r);
void cfgWiFi(const String& r);
void cfgHora(const String& r);
void cfgSistema(const String& r);
void cfgSistemaInfo();
void cfgSistemaSeg();
void cfgSistemaMan();
void paginaConfig();
// Ações (POST) e backup
bool leDecimal(String s, float& out);
bool idValido(const String& s);
void respostaReinicio(PGM_P texto);
void handleSensor();
void handlePainel();
void handleEnviar();
void handleCidade();
void handleHora();
void handlePortal();
void handleResetWiFi();
void handleReiniciar();
void handleResetGeral();
void handleExportar();
String jsonCampo(const String& j, const char* chave, bool& achou);
void handleImportar();
// Atualização do firmware
uint32_t fwEspacoMax();
String fwMd5();
String fwCampo(const char* marca, PGM_P nome);
void fwProcuraMarca(const uint8_t* b, size_t n);
void handleAtualizarEnvio();
void handleAtualizarFim();
void handleBaixarFirmware();
void handleFavicon();
// Registro
void logEvento(const String& msg);
void logAjuste(const char* r);
char logNivel(const char* txt);
String logHora(int32_t quando);
void cfgLog(const String& r);
void handleLogLimpar();

// ==========================================================================================
//  6. PÁGINAS E ESTILO (na flash)
// ==========================================================================================
// JavaScript nos textos abaixo: funções como 'const nome=()=>{...}'. Uma linha que comece com
// 'function nome(){' é lida como C++ pela IDE, que insere um protótipo e '#line' no texto.

// Estilo da /config (o mesmo da Estação Meteorológica), enviado uma vez por página
static const char CFG_CSS[] PROGMEM = R"rawliteral(<style>
*{box-sizing:border-box}
body{margin:0;min-height:100vh;color:#fff;font-family:system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;-webkit-text-size-adjust:100%;
  background:radial-gradient(1100px 460px at 85% -8%,rgba(56,209,255,.16),transparent),linear-gradient(#0b182c,#07101e) fixed}
.wrap{max-width:540px;margin:0 auto;padding:14px 14px 32px}
a{color:#81d4fa}
.vol{display:inline-flex;align-items:center;gap:6px;color:#fff;background:#ffffff14;text-decoration:none;font-size:.9rem;font-weight:500;
  padding:7px 15px 7px 11px;border-radius:999px;margin:2px 0 6px}
.vol b{color:#81d4fa;font-size:1.15rem;line-height:1;font-weight:600}
h1{font-size:1.9rem;font-weight:700;margin:.15em 0 .7em}
.cap{color:#a9c1cf;font-size:.72rem;letter-spacing:.07em;text-transform:uppercase;margin:0 6px 6px}
.grp{background:#ffffff12;border-radius:14px;overflow:hidden;margin:0 0 20px}
.it,.fld{border-top:1px solid #ffffff1a;margin-top:-1px}
.it{display:flex;align-items:center;gap:12px;padding:10px 14px;min-height:50px;color:#fff;text-decoration:none}
.fld{padding:11px 14px}
.ic{width:30px;height:30px;border-radius:8px;display:grid;place-items:center;font-size:17px;flex:none}
.tx{flex:1;min-width:0}
.tx small{display:block;color:#a9c1cf;font-size:.78rem;margin-top:2px}
.val{color:#a9c1cf;text-align:right;max-width:62%;word-break:break-word;font-size:.92rem}
.chev{color:#ffffff66;font-size:1.4rem;line-height:1}
select,input{font:inherit;color:#fff;background:#ffffff14;border:0;border-radius:9px;padding:.5em .65em}
select{max-width:58%}option{color:#000}
.it input.num{width:96px;text-align:right}
.fld input{width:100%}
.lb{display:block;color:#a9c1cf;font-size:.8rem;margin-bottom:5px}
input.sw{appearance:none;-webkit-appearance:none;width:50px;height:30px;border-radius:15px;background:#ffffff33;position:relative;flex:none;margin:0;padding:0;cursor:pointer;transition:background .2s}
input.sw::after{content:"";position:absolute;top:3px;left:3px;width:24px;height:24px;border-radius:50%;background:#fff;transition:left .2s}
input.sw:checked{background:#66bb6a}input.sw:checked::after{left:23px}
.note{color:#a9c1cf;font-size:.8rem;margin:-12px 8px 20px;line-height:1.35}
.btn{display:block;width:100%;padding:.8em;border:0;border-radius:12px;background:#81d4fa;color:#0f2027;font:inherit;font-weight:600;cursor:pointer;margin:0 0 20px}
.btn.sec{background:#ffffff1a;color:#fff}.btn.red{background:#ef5350;color:#fff}.btn:disabled{opacity:.4;cursor:not-allowed}
.mini{border:0;border-radius:9px;background:#81d4fa;color:#0f2027;font:inherit;font-weight:600;padding:.5em .9em;cursor:pointer}
.res{color:#a9c1cf;font-size:.82rem;margin-top:6px}
.res button{display:block;width:100%;text-align:left;background:#ffffff14;color:#fff;border:0;border-radius:9px;padding:.6em .7em;margin-top:6px;font:inherit;cursor:pointer}
.msg{border-radius:12px;padding:11px 14px;margin:0 0 18px;background:#66bb6a33}.msg.err{background:#ffb74d33}
.pe{text-align:center;color:#ffffff55;font-size:.75rem;margin-top:8px}
.est{display:inline-flex;align-items:center;gap:6px;font-weight:600;padding:3px 10px;border-radius:999px;font-size:.85rem;white-space:nowrap}
.est.c{background:#66bb6a26;color:#8fdc98}.est.t{background:#ffffff1a;color:#dfe7ee}.est.b{background:#ffb74d26;color:#ffcc80}.est.r{background:#ef535033;color:#ff8a80}
.abas{display:flex;background:#ffffff14;border-radius:10px;padding:3px;margin:-6px 0 18px}
.abas a{flex:1;text-align:center;padding:7px 4px;border-radius:8px;color:#a9c1cf;text-decoration:none;font-size:.86rem;font-weight:500}
.abas a.on{background:#ffffff26;color:#fff;font-weight:600}
</style>)rawliteral";

// Página principal: os números chegam por /json (a cada 10 s) e o gráfico por /historico (a cada 5 min)
static const char PAGE_HOME[] PROGMEM = R"rawliteral(<style>
.top{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px}
.nome{font-weight:700;font-size:1.15rem}.nome small{display:block;color:#a9c1cf;font-weight:400;font-size:.8rem}
.eng{width:40px;height:40px;border-radius:50%;background:#ffffff14;display:grid;place-items:center;font-size:19px;text-decoration:none}
.card{background:rgba(255,255,255,.06);border:1px solid rgba(255,255,255,.08);border-radius:16px;padding:16px;margin-bottom:12px}
.lbl{font-size:.72rem;letter-spacing:.1em;text-transform:uppercase;color:#a9c1cf;margin-bottom:6px}
.dois{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.big{font-size:2.6rem;font-weight:600;line-height:1.1}.big small{font-size:1rem;color:#a9c1cf;font-weight:500}
.mut{color:#a9c1cf;font-size:.82rem}
.mt{display:flex;align-items:center;gap:6px}.mt svg{flex:none;overflow:visible}
.mtn{font-size:1.75rem;font-weight:650;line-height:1;letter-spacing:-.02em}.mtn small{font-size:.85rem;font-weight:500;opacity:.7;margin-left:2px}
.mts{font-size:.72rem;color:#a9c1cf;margin-top:6px;line-height:1.35}.mm{text-align:center}.mm .mtn{margin-top:-4px}
.tniv{transform-box:fill-box;transform-origin:50% 100%;transform:scaleY(.06);fill:#8a9bb5;transition:transform .9s cubic-bezier(.3,.9,.3,1),fill .6s}
.tbul{fill:#8a9bb5;transition:fill .6s}.mval{stroke:#8a9bb5;transition:stroke-dashoffset .9s cubic-bezier(.3,.9,.3,1),stroke .6s}
.mpon{transform-origin:100px 100px;transform:rotate(-90deg);transition:transform .9s cubic-bezier(.3,.9,.3,1)}
@media (prefers-reduced-motion:reduce){.tniv,.mval,.mpon{transition:none}}
.ln{display:flex;justify-content:space-between;gap:10px;padding:7px 0;border-top:1px solid #ffffff14;font-size:.9rem}
.ln:first-of-type{border-top:0}.ln b{text-align:right}
.aviso{border-radius:12px;padding:10px 12px;margin-bottom:12px;font-size:.88rem;display:none}
</style>
<div class="top"><div class="nome" id="nm">--<small id="sub">--</small></div><a class="eng" href="/config" title="Configurações">⚙️</a></div>
<div class="aviso" id="avs" style="background:rgba(239,83,80,.22)"></div>
<div class="aviso" id="avp" style="background:rgba(255,183,77,.2)"></div>
<div class="dois">
<div class="card"><div class="lbl">Temperatura</div><div class="mt" id="mtT"><svg viewBox="0 0 50 120" width="39" height="94" aria-hidden="true"><path d="M12 11a7 7 0 0 1 14 0V93.05a13 13 0 1 1-14 0Z" fill="currentColor" fill-opacity=".1" stroke="currentColor" stroke-opacity=".3" stroke-width="1.5"/><rect class="tniv" x="15.5" y="8" width="7" height="94"/><circle class="tbul" cx="19" cy="104" r="9.5"/><circle cx="15.6" cy="100.5" r="2.6" fill="#fff" fill-opacity=".45"/><path d="M29 88h5M29 72h3M29 56h5M29 40h3M29 24h5M29 8h3" stroke="currentColor" stroke-opacity=".45"/><g font-size="9" fill="currentColor" fill-opacity=".75"><text x="37" y="91">0</text><text x="37" y="59">20</text><text x="37" y="27">40</text></g></svg><div><div class="mtn">--</div><div class="mts">--</div></div></div></div>
<div class="card"><div class="lbl">Umidade</div><div class="mm" id="mtH"><svg viewBox="-6 -16 212 146" width="100%" style="max-width:156px" aria-hidden="true"><path d="M20 100A80 80 0 0 1 180 100" fill="none" stroke="currentColor" stroke-opacity=".12" stroke-width="18" stroke-linecap="round"/><path class="mval" d="M20 100A80 80 0 0 1 180 100" pathLength="100" fill="none" stroke-width="18" stroke-linecap="round" stroke-dasharray="100" stroke-dashoffset="100"/><g fill="none" stroke-width="4" stroke-linecap="round" stroke-opacity=".6"><path d="M40.1 96.2A60 60 0 0 1 64.7 51.5" stroke="#ffb74d"/><path d="M81.5 42.9A60 60 0 0 1 118.5 42.9" stroke="#66bb6a"/><path d="M135.3 51.5A60 60 0 0 1 159.9 96.2" stroke="#5c6bc0"/></g><g class="mpon"><path d="M97.4 98L100 50L102.6 98Z" fill="currentColor" fill-opacity=".85"/></g><circle cx="100" cy="100" r="6" fill="currentColor" fill-opacity=".85"/><g font-size="11" text-anchor="middle" fill="currentColor" fill-opacity=".75"><text x="20" y="125">0</text><text x="180" y="125">100</text><text x="100" y="-4">50</text></g></svg><div class="mtn">--</div><div class="mts">--</div></div></div>
</div>
<div class="card"><div class="lbl">Histórico interno</div><div id="gs"></div><svg id="gr" viewBox="0 0 340 170" width="100%" style="touch-action:pan-y"></svg><div class="mut" id="gl">Juntando leituras...</div></div>
<div class="card"><div class="lbl">Estado</div>
<div class="ln"><span>Sensação térmica</span><b id="s">--</b></div>
<div class="ln"><span>Ponto de orvalho</span><b id="o">--</b></div>
<div class="ln"><span>Sinal WiFi</span><b id="w">--</b></div>
<div class="ln"><span>Painel</span><b id="p">--</b></div>
<div class="ln"><span>Próximo envio</span><b id="px">--</b></div>
<div class="ln"><span>Ligado há</span><b id="u">--</b></div></div>
<div class="pe"><span id="pe">Carregando...</span> · <a href="/sobre">Sobre</a></div>
<script>
const $=id=>document.getElementById(id);
const f1=n=>n.toFixed(1).replace('.',',');
const cor=t=>t<18?'#4dd0e1':(t<26?'#81c784':(t<32?'#ffb74d':'#ef5350'));
const tempo=s=>s<60?'menos de 1 min':(s<3600?Math.floor(s/60)+' min':(s<86400?Math.floor(s/3600)+' h '+Math.floor(s%3600/60)+' min':Math.floor(s/86400)+' d '+Math.floor(s%86400/3600)+' h'));
const orv=(t,h)=>{const a=17.62,b=243.12,g=Math.log(h/100)+a*t/(b+t);return b*g/(a-g)};
const sens=(t,h)=>{if(t<26.7||h<40)return t;const f=t*9/5+32;
const x=-42.379+2.04901523*f+10.14333127*h-.22475541*f*h-.00683783*f*f-.05481717*h*h+.00122874*f*f*h+.00085282*f*h*h-.00000199*f*f*h*h;return (x-32)*5/9};
const conf=d=>d<10?'Ar seco':(d<16?'Confortável':(d<18?'Levemente úmido':(d<21?'Abafado':(d<24?'Muito abafado':'Opressivo'))));
const corH=h=>h<30?'#ffb74d':(h<=60?'#66bb6a':(h<=70?'#4fc3f7':'#5c6bc0'));
const mtTermo=(el,t,ok,sub)=>{const c=ok?cor(t):'#8a9bb5',fr=ok?Math.min(1,(14+Math.max(0,Math.min(50,t))*1.6)/94):.06,n=el.querySelector('.tniv');
n.style.transform='scaleY('+fr+')';n.style.fill=c;el.querySelector('.tbul').style.fill=c;const v=el.querySelector('.mtn');
v.innerHTML=ok?f1(t)+'<small>°C</small>':'--';v.style.color=c;el.querySelector('.mts').innerHTML=sub};
const mtMed=(el,h,ok,sub)=>{const c=ok?corH(h):'#8a9bb5',x=ok?Math.max(0,Math.min(100,h)):0,a=el.querySelector('.mval');
a.style.strokeDashoffset=100-x;a.style.stroke=c;el.querySelector('.mpon').style.transform='rotate('+(x*1.8-90)+'deg)';
const v=el.querySelector('.mtn');v.innerHTML=ok?Math.round(h)+'<small>%</small>':'--';v.style.color=c;el.querySelector('.mts').textContent=sub};
let MM=null;
const carrega=async()=>{try{const ac=new AbortController(),to=setTimeout(()=>ac.abort(),6000);
const d=await (await fetch('/json',{cache:'no-store',signal:ac.signal})).json();clearTimeout(to);
document.title=d.n;$('nm').firstChild.textContent=d.n;$('sub').textContent=d.id+' · '+d.ip;
const ok=d.ok&&d.t!=null;
$('avs').style.display=d.ok?'none':'block';$('avs').textContent=d.lido?'⚠️ O sensor parou de responder. Mostrando a última leitura boa.':'⚠️ O sensor ainda não respondeu. Confira o módulo (GPIO2).';
const hora=new Date().toLocaleTimeString('pt-BR',{hour:'2-digit',minute:'2-digit'});
mtTermo($('mtT'),d.t,ok,ok?(MM?'mín '+f1(MM[0])+'°<br>máx '+f1(MM[1])+'°<br>':'')+'às '+hora:'sem leitura');
mtMed($('mtH'),d.h,ok,ok?conf(orv(d.t,d.h)):'sem leitura');
if(d.t!=null){$('s').textContent=f1(sens(d.t,d.h))+'°C';const o=orv(d.t,d.h);$('o').textContent=f1(o)+'°C · '+conf(o)}
$('w').textContent=d.q+'% · '+d.r+' dBm';
const P=['não configurado','✅ enviado há '+tempo(d.ph),'⚠️ falhou há '+tempo(d.ph)+' ('+d.pm+')','nenhum envio ainda'];$('p').textContent=P[d.pa];
$('avp').style.display=d.pa==2?'block':'none';$('avp').textContent='⚠️ O último envio ao painel falhou: '+d.pm+'. Tenta de novo em 2 min.';
$('px').textContent=d.pa==0?'--':(d.px>0?'em '+tempo(d.px):'agora');$('u').textContent=tempo(d.u);
$('pe').textContent='Atualizado às '+new Date().toLocaleTimeString('pt-BR',{hour:'2-digit',minute:'2-digit'})+' · v'+d.v}
catch(e){$('pe').textContent='Sem resposta do sensor...'}};
let G=null,SEL=null;
const hm=x=>new Date(x).toLocaleTimeString('pt-BR',{hour:'2-digit',minute:'2-digit'});
const desenha=()=>{if(!G)return;const{T,H,iv,fim,a,b,c,e}=G,n=T.length,X=i=>36+i*268/(n-1),Y=(v,lo,hi)=>140-(v-lo)/((hi-lo)||1)*128,quando=i=>fim-(n-1-i)*iv;
const txt=(x,y,s,f,m)=>'<text x="'+x+'" y="'+y+'" font-size="10" fill="'+f+'" text-anchor="'+m+'">'+s+'</text>';let s='';
[0,.5,1].forEach(k=>{const y=140-k*128;s+='<path d="M36 '+y+'H304" stroke="currentColor" stroke-opacity=".15"/>'+txt(31,y+3,(a+(b-a)*k).toFixed(1),'#ffb74d','end')+txt(309,y+3,Math.round(c+(e-c)*k),'#4fc3f7','start')});
[0,.5,1].forEach(k=>{const i=Math.round(k*(n-1));s+=txt(X(i),158,hm(quando(i)),'#a9c1cf','middle')});
const linha=(V,lo,hi,cr)=>{let d='',p='M';V.forEach((v,i)=>{if(v==null){p='M';return}d+=p+X(i).toFixed(1)+' '+Y(v,lo,hi).toFixed(1);p='L'});return '<path d="'+d+'" fill="none" stroke="'+cr+'" stroke-width="2" stroke-linejoin="round"/>'};
s+=linha(H,c,e,'#4fc3f7')+linha(T,a,b,'#ffb74d');
let i=SEL==null?n-1:Math.min(SEL,n-1);while(i>0&&T[i]==null)i--;
s+='<path d="M'+X(i)+' 12V140" stroke="currentColor" stroke-opacity=".5" stroke-dasharray="4 3"/>';
if(T[i]!=null)s+='<circle cx="'+X(i)+'" cy="'+Y(T[i],a,b)+'" r="4" fill="#ffb74d"/>';
if(H[i]!=null)s+='<circle cx="'+X(i)+'" cy="'+Y(H[i],c,e)+'" r="4" fill="#4fc3f7"/>';
$('gr').innerHTML=s;
$('gs').innerHTML=(SEL==null?'Última leitura ('+hm(quando(i))+')':hm(quando(i)))+' · <b style="color:#ffb74d">'+(T[i]==null?'--':T[i].toFixed(1)+'°C')+'</b> · <b style="color:#4fc3f7">'+(H[i]==null?'--':H[i]+'%')+'</b>'};
const toca=ev=>{if(!G)return;const r=$('gr').getBoundingClientRect(),x=(ev.clientX-r.left)*340/r.width;SEL=Math.max(0,Math.min(G.T.length-1,Math.round((x-36)/268*(G.T.length-1))));desenha()};
$('gr').onpointerdown=$('gr').onpointermove=toca;$('gr').onpointerleave=ev=>{if(ev.pointerType=='mouse'){SEL=null;desenha()}};
const grafico=async()=>{try{const d=await (await fetch('/historico',{cache:'no-store'})).json();
const T=d.t.map(v=>v==null?null:v/10),H=d.h,bt=T.filter(v=>v!=null),bh=H.filter(v=>v!=null);
MM=bt.length?[Math.min(...bt),Math.max(...bt)]:null;
if(bt.length<2){G=null;$('gr').innerHTML='';$('gs').textContent='';$('gl').textContent='Juntando leituras (1 ponto a cada 5 min)...';return}
const mt=Math.min(...bt),xt=Math.max(...bt),mh=Math.min(...bh),xh=Math.max(...bh);
G={T,H,iv:d.iv*1000,fim:Date.now()-d.ha*1000,a:mt-.3,b:xt+.3,c:Math.max(0,mh-1),e:Math.min(100,xh+1)};desenha();
const min=(T.length-1)*d.iv/60;
$('gl').innerHTML='<span style="color:#ffb74d">●</span> Temperatura (°C, eixo esquerdo) &nbsp; <span style="color:#4fc3f7">●</span> Umidade (%, eixo direito)<br>Últimas '+Math.floor(min/60)+' h '+Math.round(min%60)+' min · Temp '+mt.toFixed(1)+' a '+xt.toFixed(1)+'°C · Umid '+mh+' a '+xh+'%'}catch(e){}};
grafico().then(carrega);setInterval(carrega,10000);setInterval(grafico,300000);
</script>
)rawliteral";

// /config → Cidade: busca pelo nome no OpenStreetMap (Nominatim), feita pelo navegador, sem chave
static const char CIDADE_JS[] PROGMEM = R"rawliteral(<script>
const buscaCidade=async()=>{const g=id=>document.getElementById(id),q=g('q').value.trim(),R=g('res');
if(q.length<2){R.textContent='Digite pelo menos 2 letras.';return}R.textContent='Buscando...';
try{const r=await fetch('https://nominatim.openstreetmap.org/search?format=json&limit=5&accept-language=pt-BR&q='+encodeURIComponent(q));
const L=await r.json();if(!L.length){R.textContent='Nenhuma cidade encontrada.';return}R.innerHTML='';
L.forEach(c=>{const b=document.createElement('button');b.type='button';b.textContent=c.display_name;
b.onclick=()=>{g('cn').value=(c.name||c.display_name.split(',')[0]).slice(0,40);g('la').value=(+c.lat).toFixed(4);g('lo').value=(+c.lon).toFixed(4);
R.textContent='Escolhida: '+c.display_name+'. Toque em Salvar.'};R.appendChild(b)})}
catch(e){R.textContent='Falha na busca (o navegador está sem internet?). Digite a latitude e a longitude.'}};
</script>
)rawliteral";

// /config → Sistema → Segurança: força da senha e conferência da repetição
static const char SENHA_JS[] PROGMEM = R"rawliteral(<style>
.forca{display:flex;gap:4px;margin-top:8px}.forca i{flex:1;height:4px;border-radius:2px;background:#ffffff1f}
.forca.n1 i:nth-child(-n+1){background:#ef5350}.forca.n2 i:nth-child(-n+2){background:#ffb74d}
.forca.n3 i:nth-child(-n+3){background:#66bb6a}.forca.n4 i{background:#66bb6a}
.dica{font-size:.76rem;color:#a9c1cf;margin-top:5px}.dica.err{color:#ff8a80}.dica.ok{color:#8fdc98}</style>
<script>
const forca=()=>{const g=id=>document.getElementById(id),n=g('sn').value,r=g('sr').value;
let p=0;if(n.length>=8)p++;if(n.length>=12)p++;if(/[a-z]/i.test(n)&&/\d/.test(n))p++;if(/[^a-z0-9]/i.test(n))p++;p=Math.max(1,p);
const N=['','Fraca','Razoável','Boa','Forte'],d=g('sd'),q=g('sq');
g('sf').className='forca'+(n?' n'+p:'');
d.className='dica'+(!n?'':(n.length<8?' err':' ok'));
d.textContent=!n?'De 8 a 32 caracteres. Misture letras, números e símbolos.':(n.length<8?'Faltam '+(8-n.length)+' caracteres (mínimo 8)':N[p]+': '+n.length+' caracteres');
q.className='dica'+(r?(r===n?' ok':' err'):'');q.textContent=r?(r===n?'✓ As duas são iguais':'As duas não são iguais'):'';
g('sb').disabled=!(n.length>=8&&r===n)};
const mostrarSenhas=c=>{document.querySelectorAll('#fs .pw').forEach(i=>{i.type=c?'text':'password'})};
</script>
)rawliteral";

// /config → Sistema → Manutenção: escolher o .bin, conferir a marca, enviar e esperar voltar. O objeto
// FW (chip, placa, versão e espaço) vem antes, do ESP. O começo da marca fica só como códigos (PFX),
// para não haver uma 2ª cópia dela no .bin.
static const char FW_HTML[] PROGMEM = R"rawliteral(<style>
.arq{border:2px dashed #ffffff33;border-radius:12px;padding:18px 14px;text-align:center;color:#a9c1cf;cursor:pointer;margin:0 0 20px}
.arq.sob{border-color:#81d4fa;background:#81d4fa14}.arq b{display:block;color:#fff;font-size:1rem;margin-bottom:4px}
.barra{height:10px;border-radius:5px;background:#ffffff1f;overflow:hidden;margin:10px 0 6px}
.barra i{display:block;height:100%;width:0;background:#81d4fa;border-radius:5px;transition:width .3s}
.gira{display:inline-block;width:14px;height:14px;border:2px solid #81d4fa;border-top-color:transparent;border-radius:50%;animation:gira 1s linear infinite;vertical-align:-2px;margin-right:6px}
@keyframes gira{to{transform:rotate(360deg)}}.dica{font-size:.76rem;color:#a9c1cf;margin-top:5px}</style>
<div id="fwi"><div class="arq" id="fwa"><b>⬆️ Escolher o arquivo .bin ou .gz</b>ou arraste o arquivo para cá</div></div>
<input type="file" id="fwf" accept=".bin,.gz" style="display:none">
<div class="note" id="fwn" style="margin-top:-8px">Na Arduino IDE: <b>Sketch → Exportar binário compilado</b> e escolha o
<b>EstacaoSensorESP01.ino.bin</b>: a página compacta em .gz, confere e envia (um .gz pronto também serve).
Os ajustes, a senha, o WiFi e o ID do dispositivo continuam.</div>
<script>
const fg=id=>document.getElementById(id);
const PFX=[64,64,69,83,84,65,67,65,79,45,70,87,124];
const NOMES={comum:'ESP8266 com OLED externo',oled:'NodeMCU com OLED integrado',esp01:'ESP-01S + DHT11'};
let arq=null;
const acha=b=>{const n=PFX.length;for(let i=0;i+n<b.length;i++){if(b[i]!==64||b[i+1]!==64)continue;let k=2;while(k<n&&b[i+k]===PFX[k])k++;
if(k<n)continue;let s='';for(let j=i+n;j<b.length&&j<i+n+80;j++){if(b[j]===64&&b[j+1]===64)return s;if(b[j]<32||b[j]>126)break;s+=String.fromCharCode(b[j])}}return null};
const campo=(m,c)=>{const r=m.split('|').find(x=>x.indexOf(c+'=')===0);return r?r.slice(c.length+1):''};
const cmpV=(a,b)=>{const x=a.split('.').map(Number),y=b.split('.').map(Number);for(let i=0;i<3;i++){const d=(x[i]||0)-(y[i]||0);if(d)return d}return 0};
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const lin=(k,v)=>'<div class="it"><span class="tx">'+k+'</span><span class="val">'+v+'</span></div>';
const kb=n=>Math.round(n/1024)+' KB';
const outro='<button class="btn sec" type="button" onclick="inicio()">Escolher outro arquivo</button>';
const arqLin=f=>'<div class="it"><span class="ic" style="background:#ffffff1f">📦</span><span class="tx">'+esc(f.name)+'<small>'+kb(f.size)+'</small></span></div>';
const zona=()=>{const a=fg('fwa');if(!a)return;a.onclick=()=>fg('fwf').click();
a.ondragover=e=>{e.preventDefault();a.classList.add('sob')};a.ondragleave=()=>a.classList.remove('sob');
a.ondrop=e=>{e.preventDefault();a.classList.remove('sob');if(e.dataTransfer.files[0])escolhe(e.dataTransfer.files[0])}};
const inicio=()=>{arq=null;fg('fwi').innerHTML='<div class="arq" id="fwa"><b>⬆️ Escolher o arquivo .bin ou .gz</b>ou arraste o arquivo para cá</div>';fg('fwn').style.display='';zona()};
const recusa=(f,t)=>{fg('fwi').innerHTML='<div class="msg err">⛔ '+t+'</div><div class="grp">'+arqLin(f)+'</div>'+outro};
const passa=async(dado,T)=>new Uint8Array(await new Response(new Blob([dado]).stream().pipeThrough(new T('gzip'))).arrayBuffer());
// lê o arquivo e devolve o firmware aberto (para conferir) e o que será enviado (sempre .gz, se der)
const prepara=async f=>{let b=new Uint8Array(await f.arrayBuffer());
if(b[0]===31&&b[1]===139)return{b:await passa(b,DecompressionStream),envio:f};
if(b[0]!==0xE9||!window.CompressionStream)return{b,envio:f};
const z=await passa(b,CompressionStream),v=await passa(z,DecompressionStream);
if(v.length!==b.length||v.some((x,i)=>x!==b[i]))throw 0;
return{b,envio:new File([z],f.name+'.gz')}};
const escolhe=f=>{fg('fwf').value='';
if(f.size>2e6){recusa(f,'<b>Arquivo grande demais para um firmware.</b>');return}
prepara(f).then(({b,envio})=>{
if(b[0]!==0xE9){recusa(f,'<b>Não é um firmware do ESP8266.</b> Confira se escolheu o .bin exportado pela IDE (ou o .gz dele).');return}
const m=acha(b);
if(!m){recusa(f,'<b>Não é um firmware da Estação que aceite esta atualização.</b> Pode ser outro programa, sem a marca da placa.');return}
const c=campo(m,'chip'),p=campo(m,'placa'),v=campo(m,'versao');
if(c!==FW.c){recusa(f,'<b>Este arquivo é de outro chip</b> ('+esc(c)+').');return}
if(p!==FW.p){recusa(f,'<b>Este arquivo é de outra placa.</b><br>Arquivo: '+esc(NOMES[p]||p)+' · '+esc(v)+'<br>Este ESP: '+FW.n+'.');return}
if(envio.size>FW.max){recusa(f,'<b>O arquivo é maior que o espaço livre</b> ('+kb(envio.size)+'; cabe até '+kb(FW.max)+').'+(envio.name.endsWith('.gz')?'':' Seu navegador não compacta: envie o .gz.'));return}
arq=envio;const d=cmpV(v,FW.v);fg('fwn').style.display='none';
let h='<div class="grp">'+arqLin(f)+(envio!==f?lin('Compactado para envio',kb(envio.size)+' ✓ conferido'):'')+lin('Placa','<span class="est c">✓ '+FW.n+'</span>')+
lin('Versão',FW.v+' → <b>'+esc(v)+'</b>'+(d<0?' <span class="est b">mais antiga</span>':(d===0?' <span class="est t">a mesma</span>':'')))+'</div>';
if(d<0)h+='<div class="grp"><label class="it"><span class="tx">Voltar para a versão '+esc(v)+'<small>Recursos novos deixam de existir; os ajustes continuam.</small></span><input type="checkbox" class="sw" onchange="fg(\'fwb\').disabled=!this.checked"></label></div>';
h+='<button class="btn" type="button" id="fwb" onclick="envia()"'+(d<0?' disabled':'')+'>'+(d<0?'Voltar para ':(d===0?'Gravar de novo a ':'Atualizar para '))+esc(v)+'</button>'+outro;
fg('fwi').innerHTML=h;fg('fwi').dataset.v=v}).catch(()=>recusa(f,'Não foi possível ler ou compactar o arquivo (.gz corrompido ou navegador antigo).'))};
const falha=t=>{fg('fwi').innerHTML='<div class="msg err">⚠️ <b>A atualização não terminou</b> ('+esc(t)+'). Nada foi trocado: a versão '+FW.v+' continua instalada.</div>'+
'<button class="btn" type="button" onclick="envia()">Tentar de novo</button>'+outro};
const espera=v=>{fg('fwi').innerHTML='<div class="grp"><div class="fld"><span class="gira"></span><b>Arquivo conferido. Reiniciando...</b>'+
'<div class="dica" id="fwe">O ESP instala a '+esc(v)+' ao ligar e volta em uns 20 s. Esta página recarrega sozinha.</div></div></div>';
const t0=Date.now();const tenta=async()=>{try{const ac=new AbortController(),to=setTimeout(()=>ac.abort(),3000);
const r=await fetch('/json',{cache:'no-store',signal:ac.signal});clearTimeout(to);if(r.ok){location.href='/config?s=sistema&a=man&r=fw_ok';return}}catch(e){}
if(Date.now()-t0>90000){fg('fwe').textContent='O ESP não voltou em 90 s. Recarregue a página.';return}setTimeout(tenta,2000)};
setTimeout(tenta,6000)};
const envia=()=>{if(!arq)return;const v=fg('fwi').dataset.v||'';
fg('fwi').innerHTML='<div class="grp"><div class="fld"><b>Enviando '+esc(v)+'...</b><div class="barra"><i id="fwbar"></i></div><div class="dica" id="fwpt">0%</div></div></div>'+
'<div class="note" style="margin-top:-8px">Não feche esta página nem desligue o ESP. Se a conexão cair, nada muda: a versão '+FW.v+' continua.</div>';
fg('fwi').dataset.v=v;
const x=new XMLHttpRequest(),fd=new FormData();fd.append('bin',arq,arq.name);
x.open('POST','/atualizar?t='+arq.size+'&v='+encodeURIComponent(v));
x.upload.onprogress=e=>{if(!e.lengthComputable)return;const p=Math.min(100,Math.round(e.loaded*100/e.total));
fg('fwbar').style.width=p+'%';fg('fwpt').textContent=p+'% · '+kb(Math.min(e.loaded,arq.size))+' de '+kb(arq.size)};
x.onload=()=>{let j;try{j=JSON.parse(x.responseText)}catch(e){j={ok:false,erro:x.status===403?'pedido recusado pelo ESP':'resposta inválida, HTTP '+x.status}}
if(j.ok)espera(j.v||v);else falha(j.erro||'erro desconhecido')};
x.onerror=()=>falha('a conexão caiu');x.send(fd)};
fg('fwf').onchange=e=>{if(e.target.files[0])escolhe(e.target.files[0])};
zona();
</script>
)rawliteral";

// /config → Sistema → Manutenção: backup (exportar baixa o JSON; importar confere no navegador e envia)
static const char BACKUP_HTML[] PROGMEM = R"rawliteral(<div class="cap">Backup das configurações</div>
<form method="GET" action="/exportar"><button class="btn sec" type="submit">Exportar configurações</button></form>
<form method="POST" action="/importar" id="fimp"><input type="hidden" name="cfg" id="cfg">
<input type="file" id="arq" accept=".json,application/json" style="display:none" onchange="importa(this)">
<button class="btn sec" type="button" onclick="document.getElementById('arq').click()">Importar configurações</button></form>
<div class="note" style="margin-top:-8px">O arquivo leva os ajustes, inclusive a DEVICE_KEY: guarde-o com cuidado. Não leva o WiFi,
as senhas nem o ID do dispositivo. Ao importar, este ESP mantém o ID e a senha dele e reinicia.</div>
<script>
const importa=i=>{const f=i.files[0];i.value='';if(!f)return;if(f.size>2048){alert('Arquivo grande demais para um backup do sensor.');return}
const r=new FileReader();r.onload=()=>{let j;try{j=JSON.parse(r.result)}catch(e){alert('Arquivo inválido: não é um JSON.');return}
if(!j||j.formato!==1||j.projeto!=='sensor-esp01'){alert('Este arquivo não é um backup da Estação Sensor ESP-01S.');return}
if(confirm('Importar as configurações do sensor '+(j.nome||j.chip||'?')+'? Este ESP mantém o ID dele e reinicia.')){
document.getElementById('cfg').value=r.result;document.getElementById('fimp').submit()}};r.readAsText(f)};
</script>
)rawliteral";

// /config → Registro: estilo de console e o botão Baixar .txt (a lista vem pronta do ESP)
static const char LOG_HTML[] PROGMEM = R"rawliteral(<style>
.con{background:#050b14;border:1px solid #ffffff1f;border-radius:12px;padding:8px 10px;font:12px/1.5 ui-monospace,Consolas,monospace;max-height:60vh;overflow:auto;margin:0 0 14px}
.ln{display:flex;gap:8px;white-space:nowrap}.ln .hr{color:#7f93a8}.ln .tx{white-space:normal;color:#dfe7ee}
.nv{font-weight:700;min-width:44px}.nv.o{color:#66bb6a}.nv.i{color:#90a4ae}.nv.a{color:#ffb74d}.nv.e{color:#ef5350}.vz{color:#7f93a8}
.bts{display:flex;gap:8px;flex-wrap:wrap;margin:0 0 14px}.mini.sec{background:#ffffff1a;color:#fff}</style>
<div class="bts"><a class="mini" href="/config?s=log" style="text-decoration:none">↻ Atualizar</a>
<button class="mini sec" type="button" onclick="baixar()">⬇ Baixar .txt</button>
<form method="POST" action="/log/limpar" onsubmit="return confirm('Apagar o registro?')" style="margin:0"><button class="mini sec" type="submit">🗑 Limpar</button></form></div>
<script>
const baixar=()=>{const L=[...document.querySelectorAll('#lg .ln')].map(l=>[...l.children].map(c=>c.textContent).join('  '));
const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([L.join('\r\n')+'\r\n'],{type:'text/plain;charset=utf-8'}));a.download='registro-sensor.txt';a.click()};
</script>
)rawliteral";

// Página /sobre (pública)
static const char SOBRE_HTML[] PROGMEM = R"rawliteral(<div class="grp"><div class="fld" style="line-height:1.5">
Leitura extra de temperatura e umidade para o painel da <b>Estação Meteorológica</b>, num módulo ESP-01S com DHT11.
Lê o sensor a cada 10 s, envia a média ao painel e mostra os dados nesta página.</div></div>
<div class="cap">Links</div><div class="grp">
<a class="it" href="https://github.com/LuismarPavani/EstacaoSensorESP01" target="_blank" rel="noopener"><span class="tx">Código deste sensor<small>LuismarPavani/EstacaoSensorESP01</small></span><span class="chev">›</span></a>
<a class="it" href="https://github.com/LuismarPavani/Estacao-Meteorologica" target="_blank" rel="noopener"><span class="tx">Estação Meteorológica ESP8266<small>LuismarPavani/Estacao-Meteorologica</small></span><span class="chev">›</span></a>
<a class="it" href="https://github.com/LuismarPavani" target="_blank" rel="noopener"><span class="tx">GitHub do autor<small>github.com/LuismarPavani</small></span><span class="chev">›</span></a>
<a class="it" href="https://weatherstation-web.vercel.app/" target="_blank" rel="noopener"><span class="tx">Painel web<small>weatherstation-web.vercel.app</small></span><span class="chev">›</span></a></div>
<div class="note" style="margin-top:-8px">Bibliotecas: ESP8266 core, DHT sensor library (Adafruit). Busca de cidade:
OpenStreetMap (Nominatim). Licença MIT.</div>
)rawliteral";

// ==========================================================================================
//  7. RST SEGUIDO, WIFI E BOOT
// ==========================================================================================

/**
 * Conta os RST seguidos na memória RTC (só reset pelo botão: ligar na tomada zera). Devolve 1 no
 * reset comum, 2 no 2º seguido e 3 no 3º. No 2º, espera RESET_JANELA_MS antes de decidir: se vier um
 * 3º toque nesse tempo, o próximo boot é o do reset geral.
 */
uint8_t contaResets() {
  ResetRtc r;
  ESP.rtcUserMemoryRead(RTC_BLOCO, (uint32_t*)&r, sizeof(r));
  bool botao = ESP.getResetInfoPtr()->reason == REASON_EXT_SYS_RST;
  if (!botao || r.magic != RTC_MAGIC || r.n > 10) r.n = 0;
  r.magic = RTC_MAGIC;
  r.n++;
  ESP.rtcUserMemoryWrite(RTC_BLOCO, (uint32_t*)&r, sizeof(r));
  if (r.n == 2) {
    Serial.println(F("RST 2 vezes: aguardando (um 3º toque faz o reset geral)"));
    delay(RESET_JANELA_MS);
  }
  if (r.n < 3) tickerResets.once_ms(RESET_JANELA_MS, zeraResets);   // depois da janela, recomeça a contagem
  return (uint8_t)r.n;
}

/** Zera a contagem de RST seguidos. */
void zeraResets() {
  ResetRtc r = {RTC_MAGIC, 0};
  ESP.rtcUserMemoryWrite(RTC_BLOCO, (uint32_t*)&r, sizeof(r));
}

/**
 * Boot: sem WiFi salvo, abre o portal. Com WiFi salvo, tenta conectar por até 15 s; se não der,
 * segue sem rede e reconecta sozinho quando o roteador voltar.
 */
void conectaWiFiBoot() {
  if (WiFi.SSID().length() == 0) {
    Serial.println(F("Sem WiFi salvo: abrindo o portal"));
    abrePortal();                       // sempre reinicia ao terminar
  } else {
    WiFi.begin();
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000UL) delay(200);
  }
  WiFi.setAutoReconnect(true);
  wifiEstava = WiFi.status() == WL_CONNECTED;
  if (wifiEstava) {
    Serial.println(F("WiFi: ") + WiFi.SSID() + F(" · ") + WiFi.localIP().toString());
    logEvento(F("WiFi: ") + WiFi.SSID() + F(" · ") + WiFi.localIP().toString());
  } else {
    Serial.println(F("Sem WiFi: seguindo sem rede"));
    logEvento(F("WiFi: sem rede no boot"));
  }
}

/** A cada 1 s: registra quando o WiFi cai ou volta e inicia o OTA quando houver rede. */
void verificaRede(unsigned long ms) {
  if ((long)(ms - proxRede) < 0) return;
  proxRede = ms + 1000UL;
  bool agora = WiFi.status() == WL_CONNECTED;
  if (agora != wifiEstava) {
    wifiEstava = agora;
    if (agora) logEvento(F("WiFi voltou: ") + String(WiFi.RSSI()) + F(" dBm"));
    else logEvento(F("WiFi caiu"));
  }
  if (agora) iniciaOta();
}

/** OTA pela porta de rede da Arduino IDE (uma vez, com WiFi). OTA_IDE 0 desliga. */
void iniciaOta() {
#if OTA_IDE
  if (otaIniciado) return;
  ArduinoOTA.setHostname(WiFi.hostname().c_str());
  ArduinoOTA.setPassword(OTA_SENHA);
  ArduinoOTA.onStart([]() { logEvento(F("OTA: gravando firmware novo")); });
  ArduinoOTA.onError([](ota_error_t e) { logEvento(F("OTA: falhou (erro ") + String((int)e) + F(")")); });
  ArduinoOTA.begin();
  otaIniciado = true;
#endif
}

/** Registra as rotas do servidor web e o liga. */
void iniciaServidorWeb() {
  server.on(F("/"), HTTP_GET, paginaInicial);
  server.on(F("/json"), HTTP_GET, paginaJson);
  server.on(F("/historico"), HTTP_GET, paginaHistorico);
  server.on(F("/sobre"), HTTP_GET, paginaSobre);
  server.on(F("/config"), HTTP_GET, paginaConfig);
  server.on(F("/login"), HTTP_GET, paginaLogin);
  server.on(F("/login"), HTTP_POST, handleLogin);
  server.on(F("/sair"), HTTP_POST, handleSair);
  server.on(F("/sair-todos"), HTTP_POST, handleSairTodos);
  server.on(F("/senha"), HTTP_POST, handleSenha);
  server.on(F("/sensor"), HTTP_POST, handleSensor);
  server.on(F("/painel"), HTTP_POST, handlePainel);
  server.on(F("/enviar"), HTTP_POST, handleEnviar);
  server.on(F("/cidade"), HTTP_POST, handleCidade);
  server.on(F("/hora"), HTTP_POST, handleHora);
  server.on(F("/portal"), HTTP_POST, handlePortal);
  server.on(F("/reset-wifi"), HTTP_POST, handleResetWiFi);
  server.on(F("/reiniciar"), HTTP_POST, handleReiniciar);
  server.on(F("/reset-geral"), HTTP_POST, handleResetGeral);
  server.on(F("/exportar"), HTTP_GET, handleExportar);
  server.on(F("/importar"), HTTP_POST, handleImportar);
  server.on(F("/atualizar"), HTTP_POST, handleAtualizarFim, handleAtualizarEnvio);
  server.on(F("/firmware.bin"), HTTP_GET, handleBaixarFirmware);
  server.on(F("/log/limpar"), HTTP_POST, handleLogLimpar);
  server.on(F("/favicon.svg"), HTTP_GET, handleFavicon);
  server.on(F("/favicon.ico"), HTTP_GET, handleFavicon);   // pedido automático do navegador: o mesmo SVG
  server.collectHeaders("Origin", "Referer", "Cookie");   // CSRF e login
  server.begin();
}

// ==========================================================================================
//  8. SETUP E LOOP
// ==========================================================================================

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println(F("Estação Sensor ESP-01S v" FIRMWARE_VERSAO));
  EEPROM.begin(sizeof(Config));
  carregaConfig();
  logEvento(String(F("Ligado (v" FIRMWARE_VERSAO "): ")) + ESP.getResetReason());

  uint8_t resets = contaResets();
  if (resets >= 3) {                    // RST 3 vezes seguidas: reset geral
    Serial.println(F("RST 3 vezes: reset geral"));
    zeraResets();
    limpaConfig();
    apagaWiFi();
    delay(300);
    ESP.restart();
  }

  for (uint8_t k = 0; k < HIST_N; k++) { histT[k] = HIST_VAZIO; histH[k] = 255; }
  dht.begin();

  String host = String(F(HOSTNAME)) + chipHex();
  WiFi.mode(WIFI_STA);
  WiFi.hostname(host);
  if (resets == 2) abrePortal();        // RST 2 vezes seguidas: portal do WiFi (reinicia ao terminar)
  conectaWiFiBoot();
  aplicaFuso();
  iniciaServidorWeb();
  Serial.println(F("Pronto. Página: http://") + WiFi.localIP().toString() + F("/"));
}

void loop() {
  server.handleClient();
#if OTA_IDE
  if (otaIniciado) ArduinoOTA.handle();
#endif
  unsigned long ms = millis();
  leSensor(ms);
  guardaHistorico(ms);
  verificaRede(ms);
  if ((long)(ms - proxEnvio) >= 0) {
    bool ok = enviaPainel();
    unsigned long iv = (unsigned long)intervaloMin * 60000UL;
    proxEnvio = millis() + ((ok || !painelConfigurado()) ? iv : RETRY_MS);
  }
}
