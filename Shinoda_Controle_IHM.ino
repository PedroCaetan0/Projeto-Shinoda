//////////////////////////////////////////////////////////
// Teste do controle geral e individual da IHM Shinoda  //
// com ESP32                                            //
// Autor: Pedro Caetano                                 //
// Data: 24/nov/2026                                    //
//////////////////////////////////////////////////////////

#include "LumenProtocol.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RXD2 32
#define TXD2 33

extern "C" void lumen_write_bytes(uint8_t* data, uint32_t length) {
  Serial2.write(data, length);
}

extern "C" uint16_t lumen_get_byte() {
  if (Serial2.available()) {
    return Serial2.read();
  }
  return DATA_NULL;
}

#define LCM_BAUD_RATE 115200

// Endereços decimais das variáveis booleanas do projeto da IHM.
const uint16_t backlight_brightnessAddress = 100;
const uint16_t current_screen_indexAddress = 101;
const uint16_t lavagem_isligadoAddress = 125;
const uint16_t trituracao_isligadoAddress = 126;
const uint16_t secagem_isligadoAddress = 127;
const uint16_t peneira_isligadoAddress = 128;
const uint16_t ciclone_isligadoAddress = 129;
const uint16_t geral_isligadoAddress = 130;
const uint16_t secagem_temperaturaatualAddress = 131;
const uint16_t secagem_temperaturadesejadaAddress = 132;
const uint16_t modomanual_solicitadoAddress = 133;
const uint16_t voltarmenu_solicitadoAddress = 134;
const uint16_t auto_statusAddress = 135;
const uint16_t modoauto_solicitadoAddress = 136;
const uint16_t senha_teclaAddress = 141;
const uint16_t senha_slot_1Address = 142;
const uint16_t senha_slot_2Address = 143;
const uint16_t senha_slot_3Address = 144;
const uint16_t senha_slot_4Address = 145;

// Pacotes de cada variável, conforme o Code Template do UnicView Studio.
lumen_packet_t backlight_brightnessPacket = { backlight_brightnessAddress, kS32, 0 };
lumen_packet_t current_screen_indexPacket = { current_screen_indexAddress, kS32, 0 };
lumen_packet_t lavagem_isligadoPacket = { lavagem_isligadoAddress, kBool, { false } };
lumen_packet_t trituracao_isligadoPacket = { trituracao_isligadoAddress, kBool, { false } };
lumen_packet_t secagem_isligadoPacket = { secagem_isligadoAddress, kBool, { false } };
lumen_packet_t peneira_isligadoPacket = { peneira_isligadoAddress, kBool, { false } };
lumen_packet_t ciclone_isligadoPacket = { ciclone_isligadoAddress, kBool, { false } };
lumen_packet_t geral_isligadoPacket = { geral_isligadoAddress, kBool, { false } };
lumen_packet_t secagem_temperaturaatualPacket = { secagem_temperaturaatualAddress, kDouble, 0 };
lumen_packet_t secagem_temperaturadesejadaPacket = { secagem_temperaturadesejadaAddress, kDouble, 0 };
lumen_packet_t modomanual_solicitadoPacket = { modomanual_solicitadoAddress, kBool, 0 };
lumen_packet_t voltarmenu_solicitadoPacket = { voltarmenu_solicitadoAddress, kBool, 0 };
lumen_packet_t auto_statusPacket = { auto_statusAddress, kString, 0 };
lumen_packet_t modoauto_solicitadoPacket = { modoauto_solicitadoAddress, kBool, 0 };
lumen_packet_t senha_teclaPacket = { senha_teclaAddress, kS32, 0 };
lumen_packet_t senha_slot_1Packet = { senha_slot_1Address, kString, 0 };
lumen_packet_t senha_slot_2Packet = { senha_slot_2Address, kString, 0 };
lumen_packet_t senha_slot_3Packet = { senha_slot_3Address, kString, 0 };
lumen_packet_t senha_slot_4Packet = { senha_slot_4Address, kString, 0 };

//Variáveis
double temperaturaDesejadaSecagem = 0.0;
bool emStandby = true;
bool menuAtivo = false;
bool modoManualAtivo = false;
uint8_t quadroApresentacao = 0;  // 0 = sem apresentação em andamento
unsigned long inicioQuadroMs = 0;

//Controle da entrada de senha na IHM.
char senhaDigitada[5] = "";
uint8_t quantidadeDigitosSenha = 0;

//Constantes
const int32_t TELA_APRESENTACAO_1 = 8;
const int32_t TELA_APRESENTACAO_2 = 0;
const int32_t TELA_GERAL = 1;
const int32_t TELA_MENU = 9;
const int32_t TELA_STANDBY = 7;
const int32_t BRILHO_OPERACAO = 80;
const unsigned long DURACAO_QUADRO_MS = 1500;
const int32_t TELA_AUTOMATICO = 10;
const int32_t TELA_ACESSO_CALIBRACAO = 11;
const int32_t TELA_CALIBRACAO = 12;
const char SENHA_CALIBRACAO[] = "1234";  // Senha provisoria para os testes.

enum EstadoAutomatico {
  AUTO_INATIVO,
  AUTO_AGUARDANDO_START,
  AUTO_EM_EXECUCAO,
  AUTO_SUSPENSO
};

void mostrarEstadoAuto(EstadoAutomatico novoEstado, const char* texto);

EstadoAutomatico estadoAuto = AUTO_INATIVO;

lumen_packet_t* const etapas[] = {
  &lavagem_isligadoPacket,
  &trituracao_isligadoPacket,
  &secagem_isligadoPacket,
  &peneira_isligadoPacket,
  &ciclone_isligadoPacket
};

void atualizarIndicadorGeral() {
  bool todasLigadas = true;

  for (lumen_packet_t* etapa : etapas) {
    if (!etapa->data._bool) {
      todasLigadas = false;
      break;
    }
  }

  if (geral_isligadoPacket.data._bool != todasLigadas) {
    geral_isligadoPacket.data._bool = todasLigadas;
    lumen_write_packet(&geral_isligadoPacket);
  }
}

bool processarBotaoIndividual(lumen_packet_t* packet) {
  const char* const nomes[] = {
    "Lavagem", "Trituracao", "Secagem", "Peneira", "Ciclone"
  };

  for (size_t i = 0; i < sizeof(etapas) / sizeof(etapas[0]); i++) {
    lumen_packet_t* etapa = etapas[i];

    if (packet->address == etapa->address) {
      const uint8_t valor = packet->data._u8;

      if (!modoManualAtivo) {
        // Restaura o botão se o toque ocorreu fora do Manual.
        if (valor != etapa->data._bool) {
          lumen_write_packet(etapa);
        }
        return true;
      }

      if (valor > 1) {
        return true;
      }

      etapa->data._bool = (valor == 1);
      atualizarIndicadorGeral();

      Serial.print(nomes[i]);
      Serial.println(etapa->data._bool ? ": ligada" : ": desligada");
      return true;
    }
  }

  return false;
}

bool processarTeclaManual(const String& entrada) {
  if (entrada.length() != 1) {
    return false;
  }

  lumen_packet_t* etapa;

  switch (entrada[0]) {
    case 'l': etapa = &lavagem_isligadoPacket;    break;
    case 't': etapa = &trituracao_isligadoPacket; break;
    case 's': etapa = &secagem_isligadoPacket;    break;
    case 'p': etapa = &peneira_isligadoPacket;    break;
    case 'f': etapa = &ciclone_isligadoPacket;    break;
    default: return false;
  }

  if (!modoManualAtivo) {
    Serial.println("Entre no modo Manual para comandar as etapas.");
    return true;
  }

  etapa->data._bool = !etapa->data._bool;
  lumen_write_packet(etapa);
  processarBotaoIndividual(etapa);
  return true;
}

void atualizarTextoSenha(lumen_packet_t* packet, const char* texto) {
  if (packet == nullptr) {
    return;
  }

  snprintf(packet->data._string, sizeof(packet->data._string), "%s", texto);
  lumen_write_packet(packet);
}

void atualizarIndicadorSenha(uint8_t indice) {
  lumen_packet_t* indicador = nullptr;

  switch (indice) {
    case 0: indicador = &senha_slot_1Packet; break;
    case 1: indicador = &senha_slot_2Packet; break;
    case 2: indicador = &senha_slot_3Packet; break;
    case 3: indicador = &senha_slot_4Packet; break;
    default: return;
  }

  atualizarTextoSenha(indicador, "●");
}

void limparIndicadorSenha(uint8_t indice) {
  lumen_packet_t* indicador = nullptr;

  switch (indice) {
    case 0: indicador = &senha_slot_1Packet; break;
    case 1: indicador = &senha_slot_2Packet; break;
    case 2: indicador = &senha_slot_3Packet; break;
    case 3: indicador = &senha_slot_4Packet; break;
    default: return;
  }

  atualizarTextoSenha(indicador, "○");
}

void inicializarEntradaSenha() {
  quantidadeDigitosSenha = 0;
  senhaDigitada[0] = '\0';

  // O valor -1 garante que o primeiro clique, inclusive no botão 0, seja detectado.
  senha_teclaPacket.data._s32 = -1;
  lumen_write_packet(&senha_teclaPacket);

  atualizarTextoSenha(&senha_slot_1Packet, "○");
  atualizarTextoSenha(&senha_slot_2Packet, "○");
  atualizarTextoSenha(&senha_slot_3Packet, "○");
  atualizarTextoSenha(&senha_slot_4Packet, "○");
}

bool processarTeclaSenha(lumen_packet_t* packet) {
  if (packet == nullptr || packet->address != senha_teclaAddress) {
    return false;
  }

  const int32_t numero = packet->data._s32;

  if (numero == -2) {
    if (quantidadeDigitosSenha > 0) {
      quantidadeDigitosSenha--;
      senhaDigitada[quantidadeDigitosSenha] = '\0';
      limparIndicadorSenha(quantidadeDigitosSenha);

      Serial.print("Ultimo digito apagado. Digitos restantes: ");
      Serial.println(quantidadeDigitosSenha);
    } else {
      Serial.println("Nao ha digitos para apagar.");
    }
  } else if (numero == -3) {
    if (quantidadeDigitosSenha < 4) {
      Serial.println("Senha incompleta. Digite os quatro digitos.");
    } else if (strcmp(senhaDigitada, SENHA_CALIBRACAO) == 0) {
      Serial.println("Senha correta. Acesso a calibracao liberado.");
      inicializarEntradaSenha();
      abrirTela(TELA_CALIBRACAO);
    } else {
      Serial.println("Senha incorreta. Tente novamente.");
      inicializarEntradaSenha();
    }
  } else if (numero >= 0 && numero <= 9) {
    if (quantidadeDigitosSenha < 4) {
      senhaDigitada[quantidadeDigitosSenha] = static_cast<char>('0' + numero);
      senhaDigitada[quantidadeDigitosSenha + 1] = '\0';

      atualizarIndicadorSenha(quantidadeDigitosSenha);
      quantidadeDigitosSenha++;

      Serial.print("Digito recebido. Posicao preenchida: ");
      Serial.println(quantidadeDigitosSenha);
    } else {
      Serial.println("Entrada de senha completa: limite de 4 digitos.");
    }
  }

  // Restaura o valor para permitir cliques consecutivos no mesmo numero.
  senha_teclaPacket.data._s32 = -1;
  lumen_write_packet(&senha_teclaPacket);

  return true;
}

void processPacket(lumen_packet_t* packet) {
  if (packet == nullptr) {
    return;
  }

  //Recebendo os numeros digitados na tela de acesso a calibracao.
  if (processarTeclaSenha(packet)) {
    return;
  }

  //Recebendo a solicitacao do modo manual
  if (packet->address == modomanual_solicitadoAddress) {
    solicitarModoManual();
    return;
  }

  //Recebendo a solicitacao do modo auto
  if (packet->address == modoauto_solicitadoAddress) {
    solicitarModoAutomatico();
    return;
  }

  //Recebendo a solicitaco para voltar ao menu
  if (packet->address == voltarmenu_solicitadoAddress) {
    if (modoManualAtivo || estadoAuto != AUTO_INATIVO) {
      entrarNoMenu();
    }
    return;
  }

  //Recebendo a temperatura desejada
  if (packet->address == secagem_temperaturadesejadaAddress) {
    const double valorRecebido = packet->data._double;

    if (isfinite(valorRecebido)) {
      temperaturaDesejadaSecagem = valorRecebido;
      Serial.print("Temperatura desejada recebida: ");
      Serial.print(temperaturaDesejadaSecagem, 2);
      Serial.println(" C");
    }
    return;
  }

  // Os botões individuais alternam suas próprias variáveis dentro da IHM.
  // O ESP32 só precisa distribuir o comando geral para as cinco etapas.
  if (processarBotaoIndividual(packet)) {
    return;
  }

  if (packet->address != geral_isligadoPacket.address) {
    return;
  }

  const uint8_t valor = packet->data._u8;
  if (valor > 1) {
    return;
  }

  const bool ligar = (valor == 1);

  // Ignora o retorno do próprio indicador Geral.
  if (ligar == geral_isligadoPacket.data._bool) {
    return;
  }

  if (!modoManualAtivo) {
    lumen_write_packet(&geral_isligadoPacket);
    return;
  }

  geral_isligadoPacket.data._bool = ligar;

  for (lumen_packet_t* etapa : etapas) {
    etapa->data._bool = ligar;
    lumen_write_packet(etapa);
  }

  Serial.println(ligar ? "Geral: ligado" : "Geral: desligado");
}

void lerInformacaoDoMonitor() {
  if (Serial.available() == 0) {
    return;
  }

  String entrada = Serial.readStringUntil('\n');
  entrada.trim();

  if (processarComandoAutomatico(entrada)) {
    return;
  }

  //STANDBY
  if (entrada.equalsIgnoreCase("power_on")) {
    if (emStandby) {
      sairDoStandby();
    } else {
      entrarEmStandby();
    }
    return;
  }

  if (emStandby && entrada.startsWith("tela ")) {
    Serial.println("Em standby. Digite power_on para ativar.");
    return;
  }

  //SOLICITACAO MODO MANUAL
  if (entrada.equalsIgnoreCase("m")) {
    solicitarModoManual();
    return;
  }

  if (entrada == "*") {
    if (modoManualAtivo) {
      entrarNoMenu();
    }
    return;
  }

  //TELA DESEJADA
  /*
    INDICES DAS TELAS:
    0 - Apresentacao 2
    1 - Tela geral, com a imagem do processo
    2 - Lavagem
    3 - Trituração
    4 - Secagem
    5 - Peneira
    6 - Cilone
    7 - Tela Standby
    8 - Apresentacao 1
    9 - Menu
    10 - Tela Auto
    11 - Acesso a calibracao
    12 - Calibracao do sensor
  */

  if (entrada.startsWith("tela ")) {
    String argumento = entrada.substring(5);
    argumento.trim();

    const char* inicio = argumento.c_str();
    char* fim;
    long indice = strtol(inicio, &fim, 10);

    if (fim == inicio || *fim != '\0' || indice < 0 || indice > TELA_CALIBRACAO) {
      Serial.println("Use: tela N, com o indice de uma tela do projeto.");
      return;
    }

    if (quadroApresentacao != 0) {
      Serial.println("Aguarde o fim da apresentacao ou digite power_on.");
      return;
    }

    abrirTela(indice);

    Serial.print("Indice de tela enviado: ");
    Serial.println(indice);
    return;
  }

  //Processamento das teclas manuais
  if (processarTeclaManual(entrada)) {
    return;
  }

  entrada.replace(',', '.');

  //TEMPERATURA DESEJADA
  const char* inicio = entrada.c_str();
  char* fim;
  double temperatura = strtod(inicio, &fim);

  if (fim == inicio || *fim != '\0' || !isfinite(temperatura)) {
    Serial.println("Digite uma temperatura (ex.: 42.5): ");
    return;
  }

  secagem_temperaturaatualPacket.data._double = temperatura;
  lumen_write_packet(&secagem_temperaturaatualPacket);

  Serial.print("Temperatura enviada: ");
  Serial.print(temperatura, 1);
  Serial.println(" C");
}

//FUNCOES DE TELA
void abrirTela(int32_t indice) {
  current_screen_indexPacket.data._s32 = indice;
  lumen_write_packet(&current_screen_indexPacket);
}

void mostrarEstadoAuto(EstadoAutomatico novoEstado, const char* texto) {
  estadoAuto = novoEstado;

  snprintf(auto_statusPacket.data._string,
           sizeof(auto_statusPacket.data._string), "%s", texto);

  lumen_write_packet(&auto_statusPacket);
  Serial.print("Automatico: ");
  Serial.println(texto);
}

void solicitarModoAutomatico() {
  if (!menuAtivo) {
    return;
  }

  menuAtivo = false;
  modoManualAtivo = false;
  mostrarEstadoAuto(AUTO_AGUARDANDO_START, "Aguardando START");
  abrirTela(TELA_AUTOMATICO);
}

bool processarComandoAutomatico(const String& entrada) {
  if (entrada != "start" && entrada != "suspende" && entrada != "continua") {
    return false;
  }

  if (entrada == "start" && estadoAuto == AUTO_AGUARDANDO_START) {
    mostrarEstadoAuto(AUTO_EM_EXECUCAO, "Em execucao");
  } else if (entrada == "suspende" && estadoAuto == AUTO_EM_EXECUCAO) {
    mostrarEstadoAuto(AUTO_SUSPENSO, "Suspenso");
  } else if (entrada == "continua" && estadoAuto == AUTO_SUSPENSO) {
    mostrarEstadoAuto(AUTO_EM_EXECUCAO, "Em execucao");
  } else {
    Serial.println("Comando indisponivel no estado atual.");
  }

  return true;
}

void entrarNoMenu() {
  modoManualAtivo = false;
  menuAtivo = true;
  estadoAuto = AUTO_INATIVO;
  abrirTela(TELA_MENU);
  Serial.println("Estado: MENU");
}

void solicitarModoManual() {
  if (!menuAtivo) {
    return;
  }

  menuAtivo = false;
  modoManualAtivo = true;
  abrirTela(TELA_GERAL);
  Serial.println("Estado: MANUAL");
}

void ajustarBrilho(int32_t brilho) {
  backlight_brightnessPacket.data._s32 = brilho;
  lumen_write_packet(&backlight_brightnessPacket);
}

void entrarEmStandby() {
  emStandby = true;
  quadroApresentacao = 0;
  menuAtivo = false;
  modoManualAtivo = false;
  estadoAuto = AUTO_INATIVO;
  abrirTela(TELA_STANDBY);
  Serial.println("Estado: STANDBY");
}

void sairDoStandby() {
  emStandby = false;
  quadroApresentacao = 1;
  abrirTela(TELA_APRESENTACAO_1);
  inicioQuadroMs = millis();
  Serial.println("Estado: APRESENTACAO");
}

//FUNÇÃO PARA AVANÇAR OS QUADROS
void atualizarApresentacao() {
  if (quadroApresentacao == 0) {
    return;
  }

  unsigned long agora = millis();
  if (agora - inicioQuadroMs < DURACAO_QUADRO_MS) {
    return;
  }

  if (quadroApresentacao == 1) {
    abrirTela(TELA_APRESENTACAO_2);
    quadroApresentacao = 2;
    inicioQuadroMs = agora;
  } else {
    quadroApresentacao = 0;
    entrarNoMenu();
  }
}

void setup() {
  delay(1000);
  Serial.begin(LCM_BAUD_RATE);
  Serial.setTimeout(50);
  Serial2.begin(LCM_BAUD_RATE, SERIAL_8N1, RXD2, TXD2);
  inicializarEntradaSenha();
  entrarEmStandby();
  Serial.println("Iniciando...");
}

void loop() {
  lerInformacaoDoMonitor();
  atualizarApresentacao();

  while (lumen_available() > 0) {
    lumen_packet_t* currentPacket = lumen_get_first_packet();
    processPacket(currentPacket);
  }
}