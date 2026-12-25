# 🌡️ Estação Sensor ESP-01S

🇧🇷 Português · [🇺🇸 English](README.en.md)

![Plataforma](https://img.shields.io/badge/plataforma-ESP--01S-blue)
![IDE](https://img.shields.io/badge/IDE-Arduino-00979D)
![Versão](https://img.shields.io/badge/firmware-1.2.0-success)

Leitura extra de **temperatura e umidade** para o painel da [Estação Meteorológica](https://github.com/LuismarPavani/Estacao-Meteorologica), num módulo **ESP-01S + DHT11**. Lê o sensor a cada 10 s, envia a **média** ao painel (mesma API e mesmo formato de `device_id`, então o painel aceita sem mudanças) e mostra os dados numa página local. Configuração pelo navegador, com senha, atualização do firmware pelo navegador, backup e registro de eventos.

**Repositórios:** [EstacaoSensorESP01](https://github.com/LuismarPavani/EstacaoSensorESP01) (este projeto) · [Estacao-Meteorologica](https://github.com/LuismarPavani/Estacao-Meteorologica) (ESP8266)

---

## 📑 Sumário

1. [Recursos](#-recursos)
2. [Hardware](#-hardware)
3. [Gravar](#-gravar)
4. [Primeira configuração](#-primeira-configuração)
5. [Página e `/config`](#-página-e-config)
6. [Endpoints locais](#-endpoints-locais)
7. [Estrutura do código](#-estrutura-do-código)
8. [Segurança](#-segurança)
9. [Solução de problemas](#-solução-de-problemas)
10. [Histórico de versões](#-histórico-de-versões)

---

## ✨ Recursos

- Temperatura e umidade (DHT11) com calibração e **média** enviada ao painel.
- **Portal de WiFi próprio**: redes ordenadas pelo sinal, e o **IP** mostrado na tela com botões de copiar e reiniciar.
- **Gráfico interativo** das últimas 12 h (um ponto a cada 5 min), desenhado pelo navegador.
- Atualização pelo navegador: envie o `.bin` e a página **compacta** sozinha (ou envie o `.gz`).
- `/config` com senha, backup e registro de eventos.

---

## 🧰 Hardware

| Peça | Detalhe |
|---|---|
| Módulo | "ESP8266 ESP-01 01S DHT11", com o ESP-01S (1 MB de flash) encaixado |
| Sensor | DHT11 no **GPIO2** |
| Botão da placa | é o **RST** (o programa não vê o toque) |
| LED | não usado (o LED azul do ESP-01S fica no GPIO2, o mesmo do sensor) |
| Alimentação | pelos 2 pinos do módulo (o regulador da placa costuma aceitar de 3,7 a 12 V; confira no seu módulo) |

### O botão RST

| RST | O que acontece |
|---|---|
| 1 vez | só reinicia |
| **2 vezes seguidas** | abre o **portal do WiFi** (rede `EstacaoSensor`, senha `PORTAL_SENHA`) por até 5 min. Para trocar de roteador |
| **3 vezes seguidas** | **reset geral**: apaga o WiFi e os ajustes e a senha volta para a padrão |

"Seguidas" = com menos de 3 s entre um toque e outro (`RESET_JANELA_MS`). A contagem fica na memória RTC do ESP, que não apaga no reset; ligar na tomada zera.

## 💻 Gravar

1. **Arduino IDE**, placa **Generic ESP8266 Module**, com:
   - **Flash Size: 1MB (FS:none OTA:~502KB)** (sem isso, a atualização pela rede não cabe; no log da compilação aparece `eagle.flash.1m.ld`, e não `1m64`);
   - **SSL Support: All SSL ciphers**. Com *Basic SSL ciphers* o envio ao painel não funciona (o servidor usa cifras que ficam de fora);
   - Upload Speed 115200.

   Com todas as cifras, o `.bin` passa de 500 KB e não cabe mais na atualização pela rede (duas cópias em 1 MB). A página de atualização **compacta o `.bin` sozinha**. Por isso o `OTA_IDE` fica em 0.
2. **Bibliotecas:** **DHT sensor library** (Adafruit) e **Adafruit Unified Sensor**.
3. Copie o `EstacaoConfig.example.h` para `EstacaoConfig.h` e troque as senhas.
4. **1ª gravação pela USB:** tire o ESP-01S do módulo e use um adaptador USB para ESP-01 (com a chave PROG, ou o GPIO0 no GND ao ligar). Depois disso, as próximas versões vão pelo navegador (`/config` → Sistema → Manutenção). Com `OTA_IDE 1`, também pela porta de rede da IDE, se o programa ainda couber.

### 📦 Atualizar pelo navegador

1. Na IDE, **Sketch → Exportar binário compilado**.
2. Em `/config` → Sistema → Manutenção, escolha o `EstacaoSensorESP01.ino.bin`. A página **compacta em `.gz`**, confere o resultado e envia.

> ⚠️ O ESP precisa receber o `.gz`: o `.bin` não cabe na flash. Vindo de uma versão anterior à 1.2.0, ou num navegador sem compactação, gere o `.gz` antes com o `Compactar.bat` (usa o `Gerar_gz.ps1`, na mesma pasta do `.bin`), com o 7-Zip (formato gzip) ou com `gzip -9`.

## 🚀 Primeira configuração

1. Sem WiFi salvo, o ESP abre a rede **`EstacaoSensor`**. Conecte-se pelo celular (senha `PORTAL_SENHA`), toque no seu WiFi (a lista mostra o sinal) e informe a senha. Quando conectar, a tela mostra o **endereço do sensor**: toque em **Copiar endereço** e depois em **Reiniciar o sensor**.
2. Volte para a sua rede e abra o endereço copiado (ele também aparece em `/config` → WiFi, na lista de clientes do roteador e no Monitor Serial a 115200), toque na engrenagem e entre com a `CONFIG_SENHA`.
3. Em **Painel e envio**, informe a `DEVICE_KEY` do painel (a URL já vem do `EstacaoConfig.h`).
4. Em **Cidade**, busque a cidade pelo nome: o painel passa a mostrar o tempo dela e o sensor aparece no mapa.
5. Em **Sensor**, dê um nome e faça a calibração (veja abaixo).
6. Em **Sistema → Segurança**, troque a senha padrão.

No painel, o sensor aparece em **Dispositivos** como um ESP novo (`esp8266-<chip>`) depois do primeiro envio; o admin dá o nome e libera para os usuários.

## 🌐 Página e `/config`

- **Página principal** (sem login): **termômetro** animado (0 a 50 °C, cor pela faixa, mínima e máxima de 12 h) e **medidor de meio círculo** para a umidade (com o conforto), sensação térmica, ponto de orvalho com o conforto, gráfico das últimas 12 h (na RAM, de 5 em 5 min) com os dois eixos; toque ou passe o mouse para ler um ponto, sinal, último e próximo envio e tempo ligado. Atualiza a cada 10 s.
- **`/config`** (com login): **Sensor** (nome e calibração), **Painel e envio** (intervalo de 5, 10, **15**, 30 ou 60 min, URL, `DEVICE_KEY`, ID e **Enviar agora**), **Cidade** (busca pelo nome no OpenStreetMap, feita pelo navegador, sem chave; ou latitude e longitude), **WiFi** (dados, portal, apagar), **Data e hora** (fuso e horário de verão), **Sistema** (abas Informações, Segurança e Manutenção), **Registro** e **Sobre**.

### Calibração

O DHT11 fica colado no ESP e no regulador, que esquentam, e costuma ler de 2 a 5 °C a mais. Em `/config` → Sensor, ajuste de −10 a +10 °C (de 0,1 em 0,1) e de −20 a +20 % na umidade, comparando com um termômetro confiável longe da placa, depois de 30 min ligado. A página mostra o valor lido, o ajuste e o resultado. O ajuste vale para a página, o registro e o painel. O DHT11 tem precisão de ±2 °C e ±5 %.

### Envio ao painel

A cada intervalo, o ESP envia a **média** das leituras desde o último envio bem-sucedido (o DHT11 varia de 1 em 1 grau). Se falhar, tenta de novo em 2 min. Campos enviados: `device_id`, `temperature`, `humidity`, `city_id` (null), `city_name`, `lat`, `lon`, `ip`, `rssi`, `rssi_pct`, `firmware` (`esp01-1.2.0`), `battery_active` (false), `battery`, `battery_voltage`, `external_power` (null), `charge_state` (null), `sensor_ok`, `uptime_s`, `reset_reason`, `free_heap`, `chip_id` e `send_interval_s`.

### Senha, atualização e backup

Iguais aos da Estação Meteorológica:

- **Senha:** a `CONFIG_SENHA` é a de fábrica; trocada em Sistema → Segurança (só o hash com sal vai para a EEPROM); o reset geral volta a ela.
- **Atualização pelo navegador:** em Manutenção, com a marca `@@ESTACAO-FW|chip=esp8266|placa=esp01|versao=…@@` no `.bin`. Um firmware da Estação Meteorológica (placa `comum` ou `oled`) é recusado, e vice-versa.
- **Download** do firmware instalado (`sensor-esp01-<versão>.bin`, com o MD5).
- **Backup:** `sensor-<chip>.json` com os ajustes e a `DEVICE_KEY`; sem o WiFi, as senhas e o ID. Só aceita backup deste projeto (`"projeto":"sensor-esp01"`).

## 🔗 Endpoints locais

| Método | Rota | Função |
|---|---|---|
| GET | `/` | Página principal |
| GET | `/json` | Estado atual (nome, leitura calibrada, sinal, painel, tempo ligado) |
| GET | `/historico` | 12 h de 5 em 5 min (`iv` intervalo, `ha` idade do último ponto, `t` em °C × 10, `h` em %, `null` sem leitura) |
| GET | `/sobre` | Versão e links |
| GET | `/favicon.svg` | Ícone da aba (o mesmo do painel) |
| GET | `/config` e `/config?s=sensor\|painel\|cidade\|wifi\|hora\|sistema\|log` | Menu e seções (com login; Sistema com `&a=seg` ou `&a=man`) |
| GET/POST | `/login` | Entrar |
| POST | `/sair`, `/sair-todos`, `/senha` | Sair, desconectar todos, trocar a senha |
| POST | `/sensor`, `/painel`, `/enviar`, `/cidade`, `/hora` | Salvar ajustes e enviar agora |
| POST | `/portal`, `/reset-wifi`, `/reiniciar`, `/reset-geral` | WiFi e reinícios |
| GET/POST | `/exportar`, `/importar` | Backup |
| POST | `/atualizar?t=<bytes>&v=<versão>` | Firmware pelo navegador |
| GET | `/firmware.bin` | Baixar o firmware instalado |
| POST | `/log/limpar` | Apagar o registro |

## 📁 Estrutura do código

| Aba | Conteúdo |
|---|---|
| `EstacaoSensorESP01.ino` | Bibliotecas, tipos, globais, protótipos, páginas na flash, RST seguido, WiFi, `setup` e `loop` |
| `Config.ino` | EEPROM e fuso |
| `Portal.ino` | Portal do WiFi |
| `Sensor.ino` | DHT11, média e histórico |
| `Painel.ino` | Envio ao painel |
| `Web.ino` | Utilitários, login e páginas públicas |
| `WebConfig.ino` | `/config` |
| `WebAcoes.ino` | Ações (POST) e backup |
| `Atualizacao.ino` | Atualização pelo navegador e download |
| `Registro.ino` | Registro de eventos |

## 🔐 Segurança

- Não publique o `EstacaoConfig.h` (senhas). O modelo sem senhas é o `EstacaoConfig.example.h`.
- O ESP só fala HTTP: use em rede confiável e não exponha a porta 80 à internet.
- Todo POST confere a origem (CSRF) e o login. Após 5 senhas erradas seguidas, espera 1 min.

## 🩺 Solução de problemas

| Sintoma | O que verificar |
|---|---|
| **Não envia ao painel** | Compile com *SSL Support: All SSL ciphers* |
| **A atualização recusa o arquivo por tamanho** | O navegador não compactou: atualize-o ou envie o `.gz` |
| **Nenhuma rede no portal** | O ESP-01S só enxerga redes de 2,4 GHz; toque em "Buscar redes de novo" |
| **A tela "Conectando..." não atualiza** | O celular saiu da rede do sensor: reconecte e abra `192.168.4.1` |
| **Não sei o IP** | Lista de clientes do roteador, Monitor Serial a 115200, ou abra o portal (2× RST) |

## 📜 Histórico de versões

| Versão | Mudanças |
|---|---|
| **1.0.0** | Primeira versão: DHT11 no GPIO2 com calibração, média enviada ao painel (5 a 60 min), página com gráfico de 12 h, `/config` com senha trocável, cidade pelo OpenStreetMap, RST 2× = portal e 3× = reset geral, atualização pelo navegador (marca `placa=esp01`), download do firmware, backup, registro de eventos e ícone na aba do navegador |
| **1.0.1** | **Portal de WiFi próprio** (`Portal.ino`) no lugar do WiFiManager, cerca de 31 KB a menos |
| **1.0.2** | Atualização pelo navegador aceita **`.gz`** além do `.bin`; lista de redes do portal em botões (antes não carregava em alguns celulares) |
| **1.0.3** | Sinal de cada rede no portal, da mais forte para a mais fraca; endereço com botão **Copiar** em `/config` → WiFi; nome `.local` (retirado na 1.1.0) |
| **1.1.0** | O portal mostra o **IP** depois de conectar, com botões de copiar e reiniciar; retirado o `.local` (menor); **gráfico interativo** com eixos e seleção de ponto, um ponto a cada 5 min; compilação com *All SSL ciphers* |
| **1.1.1** | O portal abre no canal do roteador (menos quedas ao conectar) e avisa quando a rede escolhida está em outro canal; aviso de `.gz` na tela de atualização; scripts `Compactar.bat` e `Gerar_gz.ps1` |
| **1.2.0** | A página de atualização **compacta o `.bin` no navegador** e confere antes de enviar; links dos repositórios na página Sobre e no README |

## 🙏 Licença

MIT. Projeto irmão da Estação Meteorológica ESP8266.
