/*
 * ATUALIZAÇÃO DO FIRMWARE PELO NAVEGADOR E DOWNLOAD DO FIRMWARE INSTALADO
 *
 * O mesmo esquema da Estação Meteorológica: o .bin tem a marca "@@ESTACAO-FW|chip=esp8266|placa=esp01|
 * versao=...@@" (FW_MARCA, na aba principal). O ESP grava o arquivo no espaço livre e só ativa o novo
 * (Update.end) se a marca for deste chip e desta placa; senão descarta e o atual continua.
 *
 * Aba do sketch EstacaoSensorESP01: globais, tipos e protótipos ficam na aba principal.
 */

/** Maior .bin que cabe no espaço livre (mesma conta do atualizador do core). */
uint32_t fwEspacoMax() {
  uint32_t livre = ESP.getFreeSketchSpace();
  if (livre <= 0x1000) return 0;
  return (livre - 0x1000) & 0xFFFFF000;
}

/** MD5 do firmware instalado (calculado uma vez). */
String fwMd5() {
  static String md5;
  if (md5.length() == 0) md5 = ESP.getSketchMD5();
  return md5;
}

/** Valor de um campo da marca ("chip=esp8266|placa=esp01|versao=1.0.0"); vazio se não houver. */
String fwCampo(const char* marca, PGM_P nome) {
  String m(marca);
  String k = String(FPSTR(nome)) + '=';
  int i = m.startsWith(k) ? 0 : m.indexOf(String('|') + k);
  if (i < 0) return String();
  if (i > 0) i++;
  i += k.length();
  int f = m.indexOf('|', i);
  return f < 0 ? m.substring(i) : m.substring(i, f);
}

/** Procura a marca nos bytes que chegam (anel com os últimos 13 bytes, para achá-la entre dois pedaços). */
void fwProcuraMarca(const uint8_t* b, size_t n) {
  for (size_t i = 0; i < n && !fw.marcaFim; i++) {
    uint8_t c = b[i];
    if (fw.capturando) {
      if (c == '@' && fw.marcaLen > 0 && fw.marca[fw.marcaLen - 1] == '@') {
        fw.marca[--fw.marcaLen] = 0;
        fw.marcaFim = true;
        fw.capturando = false;
      } else if (c >= 32 && c <= 126 && fw.marcaLen < sizeof(fw.marca) - 1) {
        fw.marca[fw.marcaLen++] = (char)c;
        fw.marca[fw.marcaLen] = 0;
      } else {
        fw.capturando = false;
        fw.marcaLen = 0;
        fw.marca[0] = 0;
      }
      continue;
    }
    fw.anel[fw.anelPos] = c;
    fw.anelPos = (fw.anelPos + 1) % FW_MARCA_PREFIXO;
    if (c != '|') continue;
    bool igual = true;
    for (uint8_t k = 0; k < FW_MARCA_PREFIXO && igual; k++)
      igual = fw.anel[(fw.anelPos + k) % FW_MARCA_PREFIXO] == pgm_read_byte(&FW_MARCA[k]);
    if (igual) {
      fw.capturando = true;
      fw.marcaLen = 0;
      fw.marca[0] = 0;
    }
  }
}

/** Cada pedaço do arquivo (POST /atualizar, campo 'bin'). Login e origem são conferidos no começo. */
void handleAtualizarEnvio() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    memset(&fw, 0, sizeof(fw));
    if (!origemOk() || !logado()) {
      fw.estado = FW_RECUSADO;
      fw.erro = F("o login expirou ou o pedido veio de outro site: recarregue a página");
      return;
    }
    uint32_t max = fwEspacoMax();
    fw.total = (uint32_t)server.arg(F("t")).toInt();
    if (fw.total > max) {
      fw.estado = FW_RECUSADO;
      fw.erro = F("o arquivo é maior que o espaço livre para a atualização");
      return;
    }
    if (!Update.begin(max)) {
      fw.estado = FW_ERRO;
      fw.updErro = Update.getError();
      return;
    }
    fw.estado = FW_RECEBENDO;
    Serial.println(F("Atualização: recebendo ") + up.filename);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (fw.estado != FW_RECEBENDO) return;
    if (fw.recebido == 0) fw.gz = up.currentSize > 1 && up.buf[0] == 0x1F && up.buf[1] == 0x8B;
    if (!fw.gz) fwProcuraMarca(up.buf, up.currentSize);
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      fw.estado = FW_ERRO;
      fw.updErro = Update.getError();
      Update.end(false);
      return;
    }
    fw.recebido += up.currentSize;
    if (fw.total) {
      uint8_t p = (uint8_t)(fw.recebido >= fw.total ? 99 : (uint64_t)fw.recebido * 100 / fw.total);
      if (p >= fw.pctSerial + 10) {
        fw.pctSerial = p;
        Serial.println(F("Atualização: ") + String(p) + '%');
      }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (fw.estado != FW_RECEBENDO) return;
    if (fw.gz) {                          // .gz: exige o arquivo inteiro (a marca foi conferida no navegador)
      if (fw.recebido != fw.total) {
        fw.estado = FW_ERRO;
        fw.erro = F("o arquivo chegou incompleto");
        Update.end(false);
        return;
      }
    } else {
      if (!fw.marcaFim) {
        fw.estado = FW_RECUSADO;
        fw.erro = F("o arquivo não tem a marca da Estação (outro programa)");
        Update.end(false);
        return;
      }
      if (strncmp_P(fw.marca, PSTR(FW_MARCA_DADOS), sizeof(FW_MARCA_DADOS) - 1) != 0) {
        fw.estado = FW_RECUSADO;
        fw.erro = fwCampo(fw.marca, PSTR("chip")).equals(F("esp8266")) ? F("o arquivo é de outra placa") : F("o arquivo é de outro chip");
        Update.end(false);
        return;
      }
    }
    if (!Update.end(true)) {
      fw.estado = FW_ERRO;
      fw.updErro = Update.getError();
      return;
    }
    fw.estado = FW_OK;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (fw.estado == FW_RECEBENDO) Update.end(false);
    fw.estado = FW_ERRO;
    fw.erro = F("o envio foi interrompido");
  }
}

/** Fim do POST /atualizar: responde em JSON; deu certo, reinicia (o core instala ao ligar). */
void handleAtualizarFim() {
  server.sendHeader(F("Cache-Control"), F("no-store"));
  if (fw.estado == FW_OK) {
    String v = fw.gz ? server.arg(F("v")) : fwCampo(fw.marca, PSTR("versao"));
    Serial.println(F("Atualização: ok, versão ") + v + F(". Reiniciando..."));
    server.send(200, "application/json", String(F("{\"ok\":true,\"v\":\"")) + jsonEscape(v) + F("\"}"));
    delay(1000);
    ESP.restart();
    return;
  }
  String e;
  if (fw.estado == FW_PARADO) e = F("nenhum arquivo recebido");
  else if (fw.erro) e = fw.erro;
  else if (fw.updErro == UPDATE_ERROR_MAGIC_BYTE) e = F("não é um firmware do ESP8266");
  else if (fw.updErro == UPDATE_ERROR_FLASH_CONFIG) e = F("o arquivo foi compilado para outro tamanho de flash");
  else if (fw.updErro == UPDATE_ERROR_SPACE) e = F("não há espaço livre suficiente");
  else e = String(F("falha na gravação (erro ")) + String(fw.updErro) + ')';
  Serial.println(F("Atualização recusada: ") + e);
  if (fw.estado != FW_PARADO) logEvento(String(F("Recusado: firmware, ")) + e);
  fw.estado = FW_PARADO;
  server.send(200, "application/json", String(F("{\"ok\":false,\"erro\":\"")) + jsonEscape(e) + F("\"}"));
}

/** GET /firmware.bin (com login): o firmware em execução, lido da flash em pedaços de 512 bytes. */
void handleBaixarFirmware() {
  if (!exigeLogin()) return;
  uint32_t tam = ESP.getSketchSize();
  server.sendHeader(F("Content-Disposition"), F("attachment; filename=\"sensor-esp01-" FIRMWARE_VERSAO ".bin\""));
  server.sendHeader(F("Cache-Control"), F("no-store"));
  server.setContentLength(tam);
  server.send(200, "application/octet-stream", "");
  uint32_t buf[128];
  uint32_t pos = 0;
  while (pos < tam) {
    uint32_t n = tam - pos;
    if (n > sizeof(buf)) n = sizeof(buf);
    if (!ESP.flashRead(pos, buf, (n + 3) & ~3UL)) break;
    if (server.client().write((const uint8_t*)buf, n) != n) break;
    pos += n;
  }
  logEvento(F("Firmware baixado (") + server.client().remoteIP().toString() + ')');
}
