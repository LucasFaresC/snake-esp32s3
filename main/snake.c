/* =====================================================================
 *  Jogo da Cobrinha (Snake) - ESP32-S3 N16R8
 *  EC45C - Sistemas Microcontrolados - UTFPR-CP
 *
 *  Lucas Fares Correa Auad Pereira - RA 2706652
 *  Daniella Lima de Oliveira - RA 2678080
 *  
 * ===================================================================== */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "soc/gpio_reg.h"      /* GPIO_OUT, GPIO_IN, GPIO_ENABLE...    */
#include "soc/gpio_sig_map.h"  /* SIG_GPIO_OUT_IDX                     */
#include "soc/io_mux_reg.h"    /* IO_MUX_GPIOn_REG, pull-up, entrada   */

#include "driver/gpio.h"       /* so para a interrupcao do botao       */
#include "driver/gptimer.h"    /* o Timer0 daqui                       */
#include "driver/ledc.h"       /* o PWM daqui: o CCP do PIC            */
#include "esp_adc/adc_oneshot.h"  /* o conversor A/D                   */
#include "esp_attr.h"          /* IRAM_ATTR                            */
#include "esp_random.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"               /* a EEPROM daqui: recordes na flash    */
#include "nvs_flash.h"

/* vTaskDelay(n) conta n viradas do tick, e a primeira pode vir logo em
 * seguida: o atraso real fica entre n-1 e n ticks. O +1 garante PELO
 * MENOS x ms. Sem ele, o __delay_ms(2) do "limpar" do LCD podia durar
 * pouco mais de 1 ms, menos que os 1,52 ms do datasheet. O Wokwi nao
 * confere esses tempos, mas o HD44780 de verdade perde o comando.     */
#define __delay_ms(x)   vTaskDelay(pdMS_TO_TICKS(x) + 1)
#define __delay_us(x)   esp_rom_delay_us(x)
#ifndef PLACAR_COM_TRANSISTORES
#define PLACAR_COM_TRANSISTORES          0
#endif
/* Orientacao do joystick. Valores para o HW-504 EM PE na protoboard,
 * pinos para baixo e manche virado para o jogador (cima = lado oposto
 * aos pinos). Medido na placa: empurrar para cima aumenta o VRx e
 * empurrar para a direita aumenta o VRy, entao os eixos estao trocados.
 * Os dois "CRESCE" valem para depois da troca.
 * No Wokwi o joystick e diferente: use 1, 1 e 0.                     */
#ifndef JOYSTICK_X_CRESCE_PARA_ESQUERDA
#define JOYSTICK_X_CRESCE_PARA_ESQUERDA  0
#endif
#ifndef JOYSTICK_Y_CRESCE_PARA_CIMA
#define JOYSTICK_Y_CRESCE_PARA_CIMA      1
#endif
#ifndef JOYSTICK_EIXOS_TROCADOS
#define JOYSTICK_EIXOS_TROCADOS          1
#endif
/* 1: escreve na serial cada mudanca de direcao do joystick, com a
 * leitura crua dos dois eixos. Serve para acertar as duas opcoes acima. */
#ifndef LOG_DO_JOYSTICK
#define LOG_DO_JOYSTICK                  0
#endif


#define LCD_RS   1
#define LCD_E    2
#define LCD_D4   42
#define LCD_D5   41
#define LCD_D6   40
#define LCD_D7   39


#define DPAD_LINHA_0    47
#define DPAD_LINHA_1    21
#define DPAD_COLUNA_0   38
#define DPAD_COLUNA_1   48


#define BUZZER   14


#define JOYSTICK_EIXO_X   4      /* VRx: canal 3 do ADC1 */
#define JOYSTICK_EIXO_Y   5      /* VRy: canal 4 do ADC1 */
#define JOYSTICK_BOTAO    6      /* SW: fecha para o GND quando apertado */

#define CANAL_DO_EIXO_X   ADC_CHANNEL_3
#define CANAL_DO_EIXO_Y   ADC_CHANNEL_4

/* Display de 7 segmentos, 4 digitos, catodo comum. */
#define SEGMENTO_A   7
#define SEGMENTO_B  15
#define SEGMENTO_C  16
#define SEGMENTO_D  17
#define SEGMENTO_E  18
#define SEGMENTO_F   8
#define SEGMENTO_G   9
#define DIGITO_1    10    /* milhar, o da esquerda */
#define DIGITO_2    11
#define DIGITO_3    12
#define DIGITO_4    13    /* unidade, o da direita */

/* Os "PORTs" do ESP32-S3: nao ha PORTA, PORTB... ha dois bancos de 32 bits.
 *    GPIO 0  a 31 -> GPIO_OUT_REG  / GPIO_IN_REG  / GPIO_ENABLE_REG
 *    GPIO 32 a 48 -> GPIO_OUT1_REG / GPIO_IN1_REG / GPIO_ENABLE1_REG
 * No banco 1 o bit vale (numero do pino - 32).                        */
#define BIT_DO_BANCO_0(pino)   (1UL << (pino))
#define BIT_DO_BANCO_1(pino)   (1UL << ((pino) - 32))

#define LCD_RS_BIT   BIT_DO_BANCO_0(LCD_RS)
#define LCD_E_BIT    BIT_DO_BANCO_0(LCD_E)
#define LCD_D4_BIT   BIT_DO_BANCO_1(LCD_D4)
#define LCD_D5_BIT   BIT_DO_BANCO_1(LCD_D5)
#define LCD_D6_BIT   BIT_DO_BANCO_1(LCD_D6)
#define LCD_D7_BIT   BIT_DO_BANCO_1(LCD_D7)
#define LCD_DADOS_BITS  (LCD_D4_BIT | LCD_D5_BIT | LCD_D6_BIT | LCD_D7_BIT)

#define DPAD_LINHA_0_BIT    BIT_DO_BANCO_1(DPAD_LINHA_0)
#define DPAD_LINHA_1_BIT    BIT_DO_BANCO_0(DPAD_LINHA_1)
#define DPAD_COLUNA_0_BIT   BIT_DO_BANCO_1(DPAD_COLUNA_0)
#define DPAD_COLUNA_1_BIT   BIT_DO_BANCO_1(DPAD_COLUNA_1)

#define JOYSTICK_BOTAO_BIT  BIT_DO_BANCO_0(JOYSTICK_BOTAO)

/* Os onze pinos do placar estao todos no banco 0: uma escrita em
 * W1TC e uma em W1TS trocam o digito inteiro.                         */
#define SEGMENTO_A_BIT   BIT_DO_BANCO_0(SEGMENTO_A)
#define SEGMENTO_B_BIT   BIT_DO_BANCO_0(SEGMENTO_B)
#define SEGMENTO_C_BIT   BIT_DO_BANCO_0(SEGMENTO_C)
#define SEGMENTO_D_BIT   BIT_DO_BANCO_0(SEGMENTO_D)
#define SEGMENTO_E_BIT   BIT_DO_BANCO_0(SEGMENTO_E)
#define SEGMENTO_F_BIT   BIT_DO_BANCO_0(SEGMENTO_F)
#define SEGMENTO_G_BIT   BIT_DO_BANCO_0(SEGMENTO_G)
#define DIGITO_1_BIT     BIT_DO_BANCO_0(DIGITO_1)
#define DIGITO_2_BIT     BIT_DO_BANCO_0(DIGITO_2)
#define DIGITO_3_BIT     BIT_DO_BANCO_0(DIGITO_3)
#define DIGITO_4_BIT     BIT_DO_BANCO_0(DIGITO_4)

#define TODOS_OS_SEGMENTOS  (SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_C_BIT | \
                             SEGMENTO_D_BIT | SEGMENTO_E_BIT | SEGMENTO_F_BIT | \
                             SEGMENTO_G_BIT)
#define TODOS_OS_DIGITOS    (DIGITO_1_BIT | DIGITO_2_BIT | DIGITO_3_BIT | \
                             DIGITO_4_BIT)
#define PINOS_DO_PLACAR     (TODOS_OS_SEGMENTOS | TODOS_OS_DIGITOS)

/* Nivel dos pinos de digito com o placar todo apagado: transistor com a
 * base em 0 esta cortado; catodo ligado direto em 1 nao deixa passar
 * corrente.                                                           */
#if PLACAR_COM_TRANSISTORES
#define DIGITOS_APAGADOS   0
#else
#define DIGITOS_APAGADOS   TODOS_OS_DIGITOS
#endif

/* W1TS = write 1 to set, W1TC = write 1 to clear.
 * Escrever 1 num bit mexe so naquele bit; os zeros nao fazem nada.
 * E o LATx do PIC, so que sem o ciclo le-modifica-escreve, entao
 * nenhuma outra saida e tocada sem querer.                            */
#define LIGA_BANCO_0(mascara)      REG_WRITE(GPIO_OUT_W1TS_REG,  (mascara))
#define DESLIGA_BANCO_0(mascara)   REG_WRITE(GPIO_OUT_W1TC_REG,  (mascara))
#define LIGA_BANCO_1(mascara)      REG_WRITE(GPIO_OUT1_W1TS_REG, (mascara))
#define DESLIGA_BANCO_1(mascara)   REG_WRITE(GPIO_OUT1_W1TC_REG, (mascara))

/* =====================================================================
 *  CONFIGURACAO DOS PINOS - o lugar do TRIS
 *
 *  Cada pino passa por tres blocos em serie:
 *     IO MUX -> matriz de GPIO -> registradores GPIO_OUT / GPIO_IN
 *  O IO MUX liga pull-up e buffer de entrada, a matriz escolhe que sinal
 *  sai no pino, e os registradores GPIO sao o nivel em si.
 *
 *  Os registradores de configuracao de cada pino ficam em sequencia, a
 *  4 bytes um do outro: o do GPIO n esta em (o do GPIO 0) + 4n. Isso foi
 *  conferido contra o gpio_reg.h e o io_mux_reg.h do ESP-IDF v5.5.6 para
 *  todos os pinos usados aqui, e permite configurar pelo numero do pino.
 * ===================================================================== */
#define IO_MUX_DO_PINO(pino)          (IO_MUX_GPIO0_REG + 4 * (pino))
#define SELECAO_DE_SAIDA_DO_PINO(p)   (GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * (p))
#define CONFIGURACAO_DO_PINO(p)       (GPIO_PIN0_REG + 4 * (p))
#define DRENO_ABERTO                  GPIO_PIN0_PAD_DRIVER  /* bit 2 em todos */

static void configuraSaidaDoPino(unsigned char pino) {
    PIN_FUNC_SELECT(IO_MUX_DO_PINO(pino), PIN_FUNC_GPIO);
    REG_WRITE(SELECAO_DE_SAIDA_DO_PINO(pino), SIG_GPIO_OUT_IDX);
}

static void configuraEntradaComPullUp(unsigned char pino) {
    PIN_FUNC_SELECT(IO_MUX_DO_PINO(pino), PIN_FUNC_GPIO);
    PIN_INPUT_ENABLE(IO_MUX_DO_PINO(pino));
    PIN_PULLUP_EN(IO_MUX_DO_PINO(pino));
    PIN_PULLDWN_DIS(IO_MUX_DO_PINO(pino));
}

static const unsigned char pinosDoLcd[] = {
    LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7
};

static const unsigned char pinosDoPlacar[] = {
    SEGMENTO_A, SEGMENTO_B, SEGMENTO_C, SEGMENTO_D, SEGMENTO_E, SEGMENTO_F,
    SEGMENTO_G, DIGITO_1, DIGITO_2, DIGITO_3, DIGITO_4
};

static void portasIniciam(void) {
    unsigned char i;

    /* ---------------- LCD: seis saidas, comecando em zero ---------------- */
    for (i = 0; i < sizeof pinosDoLcd; i++) configuraSaidaDoPino(pinosDoLcd[i]);

    DESLIGA_BANCO_0(LCD_RS_BIT | LCD_E_BIT);
    DESLIGA_BANCO_1(LCD_DADOS_BITS);
    REG_WRITE(GPIO_ENABLE_W1TS_REG,  LCD_RS_BIT | LCD_E_BIT);
    REG_WRITE(GPIO_ENABLE1_W1TS_REG, LCD_DADOS_BITS);

    /* ------------- Placar: onze saidas, comecando apagado ------------- */
    for (i = 0; i < sizeof pinosDoPlacar; i++)
        configuraSaidaDoPino(pinosDoPlacar[i]);

    DESLIGA_BANCO_0(PINOS_DO_PLACAR);
    LIGA_BANCO_0(DIGITOS_APAGADOS);
    REG_WRITE(GPIO_ENABLE_W1TS_REG, PINOS_DO_PLACAR);

    /* ------------- D-pad: linhas em dreno aberto -------------
     * Escrever 1 em dreno aberto nao empurra o pino para 3,3 V, apenas
     * o solta. Assim dois botoes apertados na mesma coluna so juntam
     * duas linhas soltas, em vez de ligar uma saida em 1 direto numa
     * saida em 0, que e o curto classico de matriz sem diodos.        */
    configuraSaidaDoPino(DPAD_LINHA_0);
    configuraSaidaDoPino(DPAD_LINHA_1);
    REG_SET_BIT(CONFIGURACAO_DO_PINO(DPAD_LINHA_0), DRENO_ABERTO);
    REG_SET_BIT(CONFIGURACAO_DO_PINO(DPAD_LINHA_1), DRENO_ABERTO);

    LIGA_BANCO_1(DPAD_LINHA_0_BIT);     /* nivel 1 antes de habilitar a */
    LIGA_BANCO_0(DPAD_LINHA_1_BIT);     /* saida, para nao dar um pulso */
    REG_WRITE(GPIO_ENABLE1_W1TS_REG, DPAD_LINHA_0_BIT);
    REG_WRITE(GPIO_ENABLE_W1TS_REG,  DPAD_LINHA_1_BIT);

    /* ------------- D-pad: colunas em entrada com pull-up -------------
     * O buffer de entrada do ESP32 nao liga sozinho: sem FUN_IE o
     * GPIO_IN1_REG le zero constante naquele bit. No PIC isso nao
     * existe, basta por o TRIS em 1 e o pino ja le.                   */
    REG_WRITE(GPIO_ENABLE1_W1TC_REG, DPAD_COLUNA_0_BIT | DPAD_COLUNA_1_BIT);
    configuraEntradaComPullUp(DPAD_COLUNA_0);
    configuraEntradaComPullUp(DPAD_COLUNA_1);
}

/* =====================================================================
 *  TIMER - ritmo do jogo e multiplexacao do placar
 *
 *  E o Timer0 com interrupcao do PIC. A comparacao direta:
 *     pre-escala do T0CON       ->  resolution_hz (1 MHz: 1 contagem = 1 us)
 *     valor recarregado no TMR0 ->  alarm_count (1000 contagens = 1 ms)
 *     recarga feita na ISR      ->  auto_reload_on_alarm (o hardware recarrega)
 *     testar e zerar TMR0IF     ->  o driver faz; a funcao so trata o evento
 *
 *  A cada interrupcao, conta mais um milissegundo e acende o proximo
 *  digito do placar. Cada digito fica aceso 1 ms a cada 4 ms: sao 250
 *  quadros por segundo, bem acima dos ~50 Hz em que o olho comecaria a
 *  ver o display piscar.
 * ===================================================================== */
#define PERIODO_DO_TIMER_US   1000

static volatile unsigned long milissegundosDesdeOBoot = 0;
static volatile unsigned long nivelAltoDoDigito[4];

/* Roda dentro da interrupcao: curta, sem printf, sem delay, so registrador.
 * IRAM_ATTR poe a funcao na RAM interna, para a interrupcao nao esperar a
 * cache da flash buscar as instrucoes.                                */
static bool IRAM_ATTR interrupcaoDoTimer(gptimer_handle_t timer,
                                         const gptimer_alarm_event_data_t *evento,
                                         void *contexto) {
    static unsigned char digitoDaVez = 0;

    (void) timer;
    (void) evento;
    (void) contexto;

    milissegundosDesdeOBoot++;

    /* Apaga o placar inteiro e so entao acende o proximo digito. Na
     * ordem contraria, por um instante o digito novo mostraria os
     * segmentos do anterior (o "fantasma").
     *
     * O LCD e o teclado tambem estao no banco 0 e o laco principal pode
     * estar escrevendo neles no exato instante desta interrupcao. Com
     * le-modifica-escreve (LATB |= ...) uma das duas escritas se perderia.
     * Com W1TC e W1TS cada uma mexe so nos proprios bits: nao ha corrida. */
    DESLIGA_BANCO_0(PINOS_DO_PLACAR);
    LIGA_BANCO_0(nivelAltoDoDigito[digitoDaVez]);

    digitoDaVez = (digitoDaVez + 1) % 4;
    return false;                  /* nenhuma tarefa precisa ser acordada */
}

static void timerInicia(void) {
    gptimer_handle_t timer = NULL;
    gptimer_config_t configuracao = {
        .clk_src       = GPTIMER_CLK_SRC_DEFAULT,
        .direction     = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,           /* 1 MHz: cada contagem vale 1 us */
    };
    gptimer_alarm_config_t alarme = {
        .alarm_count  = PERIODO_DO_TIMER_US,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_event_callbacks_t eventos = {
        .on_alarm = interrupcaoDoTimer,
    };

    gptimer_new_timer(&configuracao, &timer);
    gptimer_register_event_callbacks(timer, &eventos, NULL);
    gptimer_set_alarm_action(timer, &alarme);
    gptimer_enable(timer);
    gptimer_start(timer);
}

/* =====================================================================
 *  PLACAR - display de 7 segmentos com 4 digitos
 * ===================================================================== */
static const unsigned long segmentosDoAlgarismo[10] = {
    /* 0 */ SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_C_BIT | SEGMENTO_D_BIT |
            SEGMENTO_E_BIT | SEGMENTO_F_BIT,
    /* 1 */ SEGMENTO_B_BIT | SEGMENTO_C_BIT,
    /* 2 */ SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_D_BIT | SEGMENTO_E_BIT |
            SEGMENTO_G_BIT,
    /* 3 */ SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_C_BIT | SEGMENTO_D_BIT |
            SEGMENTO_G_BIT,
    /* 4 */ SEGMENTO_B_BIT | SEGMENTO_C_BIT | SEGMENTO_F_BIT | SEGMENTO_G_BIT,
    /* 5 */ SEGMENTO_A_BIT | SEGMENTO_C_BIT | SEGMENTO_D_BIT | SEGMENTO_F_BIT |
            SEGMENTO_G_BIT,
    /* 6 */ SEGMENTO_A_BIT | SEGMENTO_C_BIT | SEGMENTO_D_BIT | SEGMENTO_E_BIT |
            SEGMENTO_F_BIT | SEGMENTO_G_BIT,
    /* 7 */ SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_C_BIT,
    /* 8 */ TODOS_OS_SEGMENTOS,
    /* 9 */ SEGMENTO_A_BIT | SEGMENTO_B_BIT | SEGMENTO_C_BIT | SEGMENTO_D_BIT |
            SEGMENTO_F_BIT | SEGMENTO_G_BIT,
};

static const unsigned long bitDoDigito[4] = {
    DIGITO_1_BIT, DIGITO_2_BIT, DIGITO_3_BIT, DIGITO_4_BIT
};

/* Monta aqui fora, uma vez so, o que a interrupcao vai copiar para os
 * pinos. Dividir por 10 mil vezes por segundo dentro dela seria
 * desperdicio. Os zeros a esquerda ficam, como no desenho da proposta.
 *
 * DIGITOS_APAGADOS ^ bitDoDigito[i] da o nivel certo nas duas montagens:
 * com transistor, 0 ^ bit liga so aquele digito em 1; ligado direto,
 * todos em 1 ^ bit poe so aquele digito em 0.                         */
static void mostraNoPlacar(unsigned int valor) {
    unsigned char algarismo[4];
    unsigned char i;

    algarismo[0] = (valor / 1000) % 10;
    algarismo[1] = (valor / 100) % 10;
    algarismo[2] = (valor / 10) % 10;
    algarismo[3] = valor % 10;

    for (i = 0; i < 4; i++) {
        nivelAltoDoDigito[i] = segmentosDoAlgarismo[algarismo[i]] |
                               (DIGITOS_APAGADOS ^ bitDoDigito[i]);
    }
}

/* =====================================================================
 *  LCD 16x2 - HD44780 em barramento de 4 bits
 * ===================================================================== */

/* Poe o nibble nas quatro linhas de dados e da o pulso de enable.
 * O display le o barramento na borda de DESCIDA do enable.            */
static void lcdEnviaNibble(unsigned char nibble) {
    unsigned long bitsEmNivelAlto = 0;

    if (nibble & 0x01) bitsEmNivelAlto |= LCD_D4_BIT;
    if (nibble & 0x02) bitsEmNivelAlto |= LCD_D5_BIT;
    if (nibble & 0x04) bitsEmNivelAlto |= LCD_D6_BIT;
    if (nibble & 0x08) bitsEmNivelAlto |= LCD_D7_BIT;

    DESLIGA_BANCO_1(LCD_DADOS_BITS);
    LIGA_BANCO_1(bitsEmNivelAlto);

    LIGA_BANCO_0(LCD_E_BIT);
    __delay_us(1);                 /* o datasheet pede 450 ns de largura */
    DESLIGA_BANCO_0(LCD_E_BIT);
    __delay_us(1);
}

/* O byte vai em dois nibbles, o de cima primeiro.
 * Como o RW esta no GND, nao da para ler o flag de ocupado do display:
 * o jeito e esperar o tempo de pior caso de cada instrucao.           */
static void lcdEscreveByte(unsigned char valor, unsigned char ehDado) {
    if (ehDado) LIGA_BANCO_0(LCD_RS_BIT);
    else        DESLIGA_BANCO_0(LCD_RS_BIT);

    lcdEnviaNibble(valor >> 4);
    lcdEnviaNibble(valor & 0x0F);

    __delay_us(60);                /* 37 us no oscilador de 270 kHz; os
                                      clones mais lentos levam ate ~53 us */
}

static void lcdComando(unsigned char comando) { lcdEscreveByte(comando, 0); }
static void lcdDado(unsigned char dado)       { lcdEscreveByte(dado, 1);    }

static void lcdEscreveTexto(const char *texto) {
    while (*texto) lcdDado((unsigned char) *texto++);
}

static void lcdLimpa(void) {
    lcdComando(0x01);
    __delay_ms(3);                 /* limpar leva 1,52 ms (mais nos clones
                                      lentos), bem mais que 37 us        */
}

/* Sequencia de despertar do datasheet. Os tres comandos de 8 bits
 * seguidos existem porque, ao ligar, o display pode estar em qualquer
 * um dos dois modos de barramento, e so depois deles e seguro pedir o
 * modo de 4 bits.                                                     */
static void lcdInicia(void) {
    __delay_ms(50);        /* o display pede mais de 40 ms apos o VDD subir */

    DESLIGA_BANCO_0(LCD_RS_BIT | LCD_E_BIT);

    lcdEnviaNibble(0x03);  __delay_ms(5);
    lcdEnviaNibble(0x03);  __delay_us(150);
    lcdEnviaNibble(0x03);  __delay_us(150);
    lcdEnviaNibble(0x02);  __delay_us(150);   /* daqui em diante, 4 bits */

    lcdComando(0x28);      /* 4 bits, 2 linhas, matriz de 5x8 pontos */
    lcdComando(0x08);      /* display apagado */
    lcdLimpa();
    lcdComando(0x06);      /* cursor anda para a direita, tela nao rola */
    lcdComando(0x0C);      /* display ligado, cursor invisivel */
}

/* =====================================================================
 *  TABULEIRO
 *
 *  Cada caractere do LCD tem 5x8 pontos. Partindo em metade de cima e
 *  metade de baixo, as 2 linhas de 16 caracteres viram 4 linhas por 16
 *  colunas: 64 casas.
 *
 *  Cada metade pode estar vazia, com cobra ou com fruta: 9 pares. Dois
 *  ja existem na ROM e nao gastam CGRAM (vazio/vazio e o espaco,
 *  cobra/cobra e o bloco cheio 0xFF) e fruta/fruta nunca acontece, pois
 *  so ha uma fruta por vez. Sobram 6 pares para as 8 posicoes da CGRAM.
 * ===================================================================== */
#define COLUNAS_DO_TABULEIRO  16
#define LINHAS_DO_TABULEIRO    4
#define TOTAL_DE_CASAS        (LINHAS_DO_TABULEIRO * COLUNAS_DO_TABULEIRO)

#define CASA_VAZIA   0
#define CASA_COBRA   1
#define CASA_FRUTA   2

static unsigned char tabuleiro[LINHAS_DO_TABULEIRO][COLUNAS_DO_TABULEIRO];

/* codigoDoCaractere[conteudo de cima][conteudo de baixo] */
static const unsigned char codigoDoCaractere[3][3] = {
    /*            baixo: VAZIA  COBRA  FRUTA */
    /* cima VAZIA */   {  ' ',   0,     1   },
    /* cima COBRA */   {   2,   0xFF,   3   },
    /* cima FRUTA */   {   4,    5,    ' '  }   /* fruta+fruta nao ocorre */
};

/* Desenho de cada metade: 4 linhas de 5 pontos.
 * A cobra e um bloco cheio, para que casas vizinhas se emendem e o
 * corpo fique continuo. A fruta e um quadradinho central, que se
 * distingue do bloco cheio mesmo num LCD pequeno.                     */
static const unsigned char desenhoDaMetade[3][4] = {
    { 0x00, 0x00, 0x00, 0x00 },   /* vazia  */
    { 0x1F, 0x1F, 0x1F, 0x1F },   /* cobra: 11111 nas quatro linhas */
    { 0x00, 0x0E, 0x0E, 0x00 },   /* fruta: 01110 nas duas do meio  */
};

static void lcdCriaCaracteresDoTabuleiro(void) {
    unsigned char conteudoDeCima, conteudoDeBaixo, linha;
    unsigned char pontosDoCaractere[8];

    for (conteudoDeCima = 0; conteudoDeCima < 3; conteudoDeCima++) {
        for (conteudoDeBaixo = 0; conteudoDeBaixo < 3; conteudoDeBaixo++) {
            unsigned char codigo =
                codigoDoCaractere[conteudoDeCima][conteudoDeBaixo];

            if (codigo > 7) continue;   /* ' ' e 0xFF ja vem da ROM */

            const unsigned char *pontosDeCima  = desenhoDaMetade[conteudoDeCima];
            const unsigned char *pontosDeBaixo = desenhoDaMetade[conteudoDeBaixo];

            for (linha = 0; linha < 4; linha++) {
                pontosDoCaractere[linha]     = pontosDeCima[linha];
                pontosDoCaractere[linha + 4] = pontosDeBaixo[linha];
            }

            /* 0x40 e o comando que aponta para a CGRAM; cada caractere
             * ocupa 8 bytes, entao o endereco do caractere n e 0x40+8n */
            lcdComando(0x40 + codigo * 8);
            for (linha = 0; linha < 8; linha++) lcdDado(pontosDoCaractere[linha]);
        }
    }

    lcdComando(0x80);   /* volta o ponteiro do display para a DDRAM */
}

/* Copia do que esta escrito agora em cada posicao do display, para
 * redesenhar so o que mudou. 0xFE nunca e usado pelo tabuleiro, entao
 * serve para marcar "nao sei o que esta la".                          */
#define CARACTERE_DESCONHECIDO   0xFE

static unsigned char caractereNaTela[2][COLUNAS_DO_TABULEIRO];

/* Depois de qualquer outra tela (menu, pausa), o display deixou de
 * mostrar o tabuleiro: o proximo desenho tem de reescrever tudo.      */
static void esqueceOQueEstaNaTela(void) {
    unsigned char linha, coluna;

    for (linha = 0; linha < 2; linha++)
        for (coluna = 0; coluna < COLUNAS_DO_TABULEIRO; coluna++)
            caractereNaTela[linha][coluna] = CARACTERE_DESCONHECIDO;
}

/* Reescreve so os caracteres que mudaram, como pede a proposta. Num
 * passo comum mudam dois ou tres (cabeca, cauda e talvez a fruta),
 * contra 32 se o tabuleiro inteiro fosse reenviado.
 *
 * Depois de cada caractere o display avanca o cursor sozinho, entao
 * so e preciso reposiciona-lo quando se pula alguma coluna.           */
static void lcdDesenhaTabuleiro(void) {
    unsigned char linhaDoDisplay, coluna;

    for (linhaDoDisplay = 0; linhaDoDisplay < 2; linhaDoDisplay++) {
        unsigned char linhaDeCima = linhaDoDisplay * 2;
        unsigned char inicioDaLinha = (linhaDoDisplay == 0) ? 0x80 : 0xC0;
        unsigned char cursorJaEstaAqui = 0;

        for (coluna = 0; coluna < COLUNAS_DO_TABULEIRO; coluna++) {
            unsigned char metadeDeCima  = tabuleiro[linhaDeCima][coluna];
            unsigned char metadeDeBaixo = tabuleiro[linhaDeCima + 1][coluna];
            unsigned char codigo = codigoDoCaractere[metadeDeCima][metadeDeBaixo];

            if (codigo == caractereNaTela[linhaDoDisplay][coluna]) {
                cursorJaEstaAqui = 0;
                continue;
            }

            if (!cursorJaEstaAqui) lcdComando(inicioDaLinha + coluna);
            lcdDado(codigo);
            caractereNaTela[linhaDoDisplay][coluna] = codigo;
            cursorJaEstaAqui = 1;
        }
    }
}

/* =====================================================================
 *  A COBRA
 *
 *  O corpo e uma fila circular; cada casa cabe num byte, na forma
 *  linha * 16 + coluna, de 0 a 63. A cada passo a cabeca entra numa casa
 *  nova e a cauda sai da ultima, exceto ao comer. Assim o custo de um
 *  passo nao depende do tamanho da cobra, ao contrario de deslocar um
 *  vetor inteiro.
 * ===================================================================== */
static unsigned char corpoDaCobra[TOTAL_DE_CASAS];
static unsigned char indiceDaCabeca;
static unsigned char indiceDaCauda;
static unsigned char comprimentoDaCobra;

#define DIRECAO_CIMA       0
#define DIRECAO_BAIXO      1
#define DIRECAO_ESQUERDA   2
#define DIRECAO_DIREITA    3
#define DIRECAO_NENHUMA  255

static const signed char avancoDaLinha[4]   = { -1, +1,  0,  0 };
static const signed char avancoDaColuna[4]  = {  0,  0, -1, +1 };
static const unsigned char direcaoOposta[4] = { DIRECAO_BAIXO, DIRECAO_CIMA,
                                                DIRECAO_DIREITA, DIRECAO_ESQUERDA };

#define PASSO_NORMAL      0
#define PASSO_COMEU       1
#define FIM_POR_COLISAO   2
#define FIM_POR_VITORIA   3

/* Sorteia uma casa livre contando quantas existem e escolhendo a
 * k-esima. Sortear uma casa qualquer e repetir ate cair numa livre
 * trava quando o tabuleiro esta quase cheio, que e justamente o fim de
 * uma partida boa. Assim o custo e sempre o mesmo: duas varreduras.   */
static void sorteiaNovaFruta(void) {
    unsigned char linha, coluna;
    unsigned int casasLivres = 0;
    unsigned int escolhida;

    for (linha = 0; linha < LINHAS_DO_TABULEIRO; linha++)
        for (coluna = 0; coluna < COLUNAS_DO_TABULEIRO; coluna++)
            if (tabuleiro[linha][coluna] == CASA_VAZIA) casasLivres++;

    if (casasLivres == 0) return;   /* tabuleiro cheio: a partida ja foi ganha */

    escolhida = esp_random() % casasLivres;

    for (linha = 0; linha < LINHAS_DO_TABULEIRO; linha++) {
        for (coluna = 0; coluna < COLUNAS_DO_TABULEIRO; coluna++) {
            if (tabuleiro[linha][coluna] != CASA_VAZIA) continue;
            if (escolhida == 0) {
                tabuleiro[linha][coluna] = CASA_FRUTA;
                return;
            }
            escolhida--;
        }
    }
}

static void iniciaPartida(void) {
    unsigned char linha, coluna, i;

    for (linha = 0; linha < LINHAS_DO_TABULEIRO; linha++)
        for (coluna = 0; coluna < COLUNAS_DO_TABULEIRO; coluna++)
            tabuleiro[linha][coluna] = CASA_VAZIA;

    /* cobra de tres casas, deitada na linha 1, olhando para a direita */
    comprimentoDaCobra = 3;
    indiceDaCauda  = 0;
    indiceDaCabeca = comprimentoDaCobra - 1;

    for (i = 0; i < comprimentoDaCobra; i++) {
        corpoDaCobra[i] = 1 * COLUNAS_DO_TABULEIRO + (2 + i);
        tabuleiro[1][2 + i] = CASA_COBRA;
    }

    sorteiaNovaFruta();
}

static unsigned char executaUmPassoDoJogo(unsigned char direcao,
                                          unsigned char modoDificil) {
    unsigned char posicaoDaCabeca = corpoDaCobra[indiceDaCabeca];
    int linha  = posicaoDaCabeca / COLUNAS_DO_TABULEIRO;
    int coluna = posicaoDaCabeca % COLUNAS_DO_TABULEIRO;
    unsigned char vaiComerFruta;

    linha  += avancoDaLinha[direcao];
    coluna += avancoDaColuna[direcao];

    /* No Facil a cobra atravessa a borda e reaparece do lado oposto.
     * No Dificil, encostar na borda encerra a partida.                */
    if (linha < 0 || linha >= LINHAS_DO_TABULEIRO ||
        coluna < 0 || coluna >= COLUNAS_DO_TABULEIRO) {

        if (modoDificil) return FIM_POR_COLISAO;

        if (linha  < 0) linha  = LINHAS_DO_TABULEIRO  - 1;
        if (coluna < 0) coluna = COLUNAS_DO_TABULEIRO - 1;
        if (linha  >= LINHAS_DO_TABULEIRO)  linha  = 0;
        if (coluna >= COLUNAS_DO_TABULEIRO) coluna = 0;
    }

    vaiComerFruta = (tabuleiro[linha][coluna] == CASA_FRUTA);

    /* A cauda sai do tabuleiro ANTES do teste de colisao. Sem isso,
     * entrar na casa da propria cauda, que vai desocupar neste mesmo
     * passo, seria contado como batida - e o jogador morreria andando
     * em circulo com a cobra justinha.                                */
    if (!vaiComerFruta) {
        unsigned char posicaoDaCauda = corpoDaCobra[indiceDaCauda];
        tabuleiro[posicaoDaCauda / COLUNAS_DO_TABULEIRO]
                 [posicaoDaCauda % COLUNAS_DO_TABULEIRO] = CASA_VAZIA;
        indiceDaCauda = (indiceDaCauda + 1) % TOTAL_DE_CASAS;
        comprimentoDaCobra--;
    }

    if (tabuleiro[linha][coluna] == CASA_COBRA) return FIM_POR_COLISAO;

    indiceDaCabeca = (indiceDaCabeca + 1) % TOTAL_DE_CASAS;
    corpoDaCobra[indiceDaCabeca] = linha * COLUNAS_DO_TABULEIRO + coluna;
    tabuleiro[linha][coluna] = CASA_COBRA;
    comprimentoDaCobra++;

    if (vaiComerFruta) {
        if (comprimentoDaCobra >= TOTAL_DE_CASAS) return FIM_POR_VITORIA;
        sorteiaNovaFruta();
        return PASSO_COMEU;
    }

    return PASSO_NORMAL;
}

#define INTERVALO_INICIAL_MS   400   /* tempo entre dois passos, no inicio */
#define INTERVALO_MINIMO_MS    160   /* piso: abaixo disso fica injogavel  */
#define ACELERACAO_POR_FRUTA    20   /* quanto o passo encurta a cada fruta */
#define PERIODO_DE_VARREDURA    20   /* de quanto em quanto se le a entrada */
#define RESOLUCAO_DO_BUZZER   LEDC_TIMER_10_BIT
#define MEIO_CICLO            512     /* 50 % de 1024: onda quadrada */

/* Notas usadas, em hertz. */
#define NOTA_DO5    523
#define NOTA_MI5    659
#define NOTA_SOL5   784
#define NOTA_LA5    880
#define NOTA_DO6   1047
#define NOTA_SOL4   392
#define NOTA_MI4    330
#define NOTA_DO4    262

static unsigned char somTocando = 0;
static unsigned long instanteDeCalar;

static void buzzerInicia(void) {
    ledc_timer_config_t configuracaoDoTemporizador = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .duty_resolution = RESOLUCAO_DO_BUZZER,
        .timer_num       = LEDC_TIMER_0,
        .freq_hz         = NOTA_LA5,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ledc_channel_config_t configuracaoDoCanal = {
        .gpio_num   = BUZZER,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .timer_sel  = LEDC_TIMER_0,
        .duty       = 0,          /* comeca mudo */
        .hpoint     = 0,
    };

    ledc_timer_config(&configuracaoDoTemporizador);
    ledc_channel_config(&configuracaoDoCanal);
}

static void buzzerCala(void) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    somTocando = 0;
}

static void buzzerLiga(unsigned int frequencia) {
    ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, frequencia);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, MEIO_CICLO);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

/* Dispara um bipe e volta na hora; quem desliga e atualizaSom(), que os
 * lacos de espera chamam. O fim do som e marcado no relogio do timer,
 * entao a duracao nao depende de quanto o laco demorou em cada volta. */
static void iniciaBipe(unsigned int frequencia, unsigned int duracaoMs) {
    buzzerLiga(frequencia);
    instanteDeCalar = milissegundosDesdeOBoot + duracaoMs;
    somTocando = 1;
}

/* A diferenca convertida para long continua certa quando o contador de
 * milissegundos da a volta, depois de 49 dias ligado.                 */
static void atualizaSom(void) {
    if (somTocando && (long) (milissegundosDesdeOBoot - instanteDeCalar) >= 0)
        buzzerCala();
}

/* Esta versao trava de proposito: so e usada fora da partida, quando
 * nao ha mais nada acontecendo.                                       */
static void tocaNotaEEspera(unsigned int frequencia, unsigned int duracaoMs) {
    buzzerLiga(frequencia);
    __delay_ms(duracaoMs);
    buzzerCala();
    __delay_ms(20);          /* silencio curto para separar as notas */
}

/* =====================================================================
 *  TECLADO MATRICIAL 2x2 (D-pad)
 *
 *               COLUNA_0 = 38      COLUNA_1 = 48
 *    LINHA_0 = 47 --[ 'E' ]-----------[ 'C' ]
 *    LINHA_1 = 21 --[ 'B' ]-----------[ 'D' ]
 * ===================================================================== */
static char getTecla(void) {
    char tecla = ' ';

    DESLIGA_BANCO_1(DPAD_LINHA_0_BIT);     /* aterra a linha 0 */
    LIGA_BANCO_0(DPAD_LINHA_1_BIT);        /* e solta a linha 1 */
    __delay_us(50);                        /* deixa o pull-up subir */
    if (!(REG_READ(GPIO_IN1_REG) & DPAD_COLUNA_0_BIT))      tecla = 'E';
    else if (!(REG_READ(GPIO_IN1_REG) & DPAD_COLUNA_1_BIT)) tecla = 'C';

    LIGA_BANCO_1(DPAD_LINHA_0_BIT);
    DESLIGA_BANCO_0(DPAD_LINHA_1_BIT);     /* agora aterra a linha 1 */
    __delay_us(50);
    if (!(REG_READ(GPIO_IN1_REG) & DPAD_COLUNA_0_BIT))      tecla = 'B';
    else if (!(REG_READ(GPIO_IN1_REG) & DPAD_COLUNA_1_BIT)) tecla = 'D';

    LIGA_BANCO_0(DPAD_LINHA_1_BIT);        /* deixa as duas soltas */
    return tecla;
}

/* =====================================================================
 *  JOYSTICK - conversor A/D (ADC1)
 *
 *  O paralelo com o A/D do PIC:
 *     ADCON0: canal e GO/DONE       ->  adc_oneshot_read() dispara e espera
 *     ADCON1: tensoes de referencia ->  atenuacao de 12 dB: mede de 0 a ~3,1 V
 *     ADCON2: tempo e justificacao  ->  12 bits, de 0 a 4095 (no PIC, 10 bits)
 *     ADRESH:ADRESL                 ->  o valor devolvido no int
 *
 *  Com a alavanca solta cada eixo fica perto da metade da escala, mas
 *  esse "meio" varia de modulo para modulo e o A/D do ESP32 nao e
 *  perfeitamente linear. Por isso o centro e medido no boot em vez de
 *  supor 2048: nao mexa no joystick enquanto a placa liga.
 * ===================================================================== */
#define LIMIAR_PARA_INCLINAR   1200   /* ~30 % do curso: conta como inclinado */
#define LIMIAR_PARA_SOLTAR      600   /* volta a "solto" so abaixo disto      */
#define LEITURAS_DE_CALIBRACAO    8

static adc_oneshot_unit_handle_t conversorAD;
static int centroDoEixoX = 2048;
static int centroDoEixoY = 2048;

static int leEixoDoJoystick(adc_channel_t canal) {
    int leitura = 0;

    adc_oneshot_read(conversorAD, canal, &leitura);
    return leitura;
}

static void joystickInicia(void) {
    adc_oneshot_unit_init_cfg_t configuracaoDaUnidade = {
        .unit_id = ADC_UNIT_1,
    };
    adc_oneshot_chan_cfg_t configuracaoDoCanal = {
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    int somaDoEixoX = 0, somaDoEixoY = 0, leitura;

    adc_oneshot_new_unit(&configuracaoDaUnidade, &conversorAD);
    adc_oneshot_config_channel(conversorAD, CANAL_DO_EIXO_X, &configuracaoDoCanal);
    adc_oneshot_config_channel(conversorAD, CANAL_DO_EIXO_Y, &configuracaoDoCanal);

    for (leitura = 0; leitura < LEITURAS_DE_CALIBRACAO; leitura++) {
        somaDoEixoX += leEixoDoJoystick(CANAL_DO_EIXO_X);
        somaDoEixoY += leEixoDoJoystick(CANAL_DO_EIXO_Y);
        __delay_ms(10);
    }
    centroDoEixoX = somaDoEixoX / LEITURAS_DE_CALIBRACAO;
    centroDoEixoY = somaDoEixoY / LEITURAS_DE_CALIBRACAO;
}

/* Traduz a posicao da alavanca na mesma letra que o D-pad devolve, e o
 * resto do programa nao precisa saber de onde veio o comando. Vale o
 * eixo mais inclinado.
 *
 * Usa histerese, como um Schmitt trigger: para virar "inclinado" o
 * desvio tem de passar de LIMIAR_PARA_INCLINAR, mas para voltar a
 * "solto" tem de cair abaixo de LIMIAR_PARA_SOLTAR. Sem essa faixa, o
 * ruido do A/D perto de um limiar unico faria a leitura oscilar, e no
 * menu cada oscilacao contaria como um toque novo.                    */
static char getDirecaoDoJoystick(void) {
    static char direcaoAnterior = ' ';
    int desvioDoX = leEixoDoJoystick(CANAL_DO_EIXO_X) - centroDoEixoX;
    int desvioDoY = leEixoDoJoystick(CANAL_DO_EIXO_Y) - centroDoEixoY;
    int limiar = (direcaoAnterior == ' ') ? LIMIAR_PARA_INCLINAR
                                          : LIMIAR_PARA_SOLTAR;

    /* Modulo girado 90 graus: o VRx passa a medir o movimento vertical. */
    int desvioParaEsquerda = JOYSTICK_EIXOS_TROCADOS ? desvioDoY : desvioDoX;
    int desvioParaCima     = JOYSTICK_EIXOS_TROCADOS ? desvioDoX : desvioDoY;

    if (!JOYSTICK_X_CRESCE_PARA_ESQUERDA) desvioParaEsquerda = -desvioParaEsquerda;
    if (!JOYSTICK_Y_CRESCE_PARA_CIMA)     desvioParaCima     = -desvioParaCima;

    if (abs(desvioParaEsquerda) < limiar && abs(desvioParaCima) < limiar)
        direcaoAnterior = ' ';
    else if (abs(desvioParaEsquerda) > abs(desvioParaCima))
        direcaoAnterior = (desvioParaEsquerda > 0) ? 'E' : 'D';
    else
        direcaoAnterior = (desvioParaCima > 0) ? 'C' : 'B';

#if LOG_DO_JOYSTICK
    {
        static char direcaoJaMostrada = ' ';
        if (direcaoAnterior != direcaoJaMostrada) {
            printf("JOY %c  x=%d y=%d  (centro %d %d)\n", direcaoAnterior,
                   leEixoDoJoystick(CANAL_DO_EIXO_X),
                   leEixoDoJoystick(CANAL_DO_EIXO_Y),
                   centroDoEixoX, centroDoEixoY);
            direcaoJaMostrada = direcaoAnterior;
        }
    }
#endif

    return direcaoAnterior;
}

static volatile unsigned char botaoDoJoystickApertado = 0;

static void IRAM_ATTR interrupcaoDoBotao(void *argumento) {
    (void) argumento;
    botaoDoJoystickApertado = 1;
}

static void botaoInicia(void) {
    gpio_config_t configuracaoDoBotao = {
        .pin_bit_mask = 1ULL << JOYSTICK_BOTAO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,     /* o SW so fecha para o GND */
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_NEGEDGE,
    };

    gpio_config(&configuracaoDoBotao);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(JOYSTICK_BOTAO, interrupcaoDoBotao, NULL);
}

static unsigned char botaoEstaApertado(void) {
    return !(REG_READ(GPIO_IN_REG) & JOYSTICK_BOTAO_BIT);
}


static unsigned char botaoFoiApertado(void) {
    if (!botaoDoJoystickApertado) return 0;

    while (botaoEstaApertado()) __delay_ms(10);
    __delay_ms(50);                /* o repique da soltura acaba aqui dentro */
    botaoDoJoystickApertado = 0;
    return 1;
}

/* =====================================================================
 *  ENTRADA DO JOGADOR
 *  D-pad e joystick devolvem as mesmas letras: C, B, E, D ou ' '.
 *  Se os dois forem usados juntos, vale o D-pad.
 * ===================================================================== */
static char leEntrada(void) {
    char tecla = getTecla();

    if (tecla != ' ') return tecla;
    return getDirecaoDoJoystick();
}

static unsigned char direcaoDaEntrada(char entrada) {
    switch (entrada) {
        case 'C': return DIRECAO_CIMA;
        case 'B': return DIRECAO_BAIXO;
        case 'E': return DIRECAO_ESQUERDA;
        case 'D': return DIRECAO_DIREITA;
        default:  return DIRECAO_NENHUMA;
    }
}

/* Devolve a entrada so no instante em que ela comeca, e nao enquanto
 * fica segurada. No jogo isso nao importa, porque a direcao vale ate o
 * jogador mudar, mas no menu importa: sem isto, segurar por um instante
 * percorreria a lista inteira de opcoes.                              */
static char leEntradaRecemDada(void) {
    static char entradaAnterior = ' ';
    char entrada = leEntrada();

    if (entrada == entradaAnterior) return ' ';

    __delay_ms(20);                        /* antirrepique */
    if (leEntrada() != entrada) return ' '; /* era so repique */

    entradaAnterior = entrada;
    return entrada;                        /* ' ' quando foi soltura */
}

/* Espera o jogador soltar tudo, dar um comando novo por qualquer
 * entrada e soltar de novo. Sem o primeiro "soltar", a tecla que matou
 * a cobra pularia a tela no mesmo instante; sem o ultimo, a mesma tecla
 * ainda apertada seria lida pela tela seguinte.                       */
static void esperaQualquerComando(void) {
    while (leEntrada() != ' ') __delay_ms(PERIODO_DE_VARREDURA);
    (void) botaoFoiApertado();             /* descarta um aperto antigo */

    while (leEntrada() == ' ' && !botaoFoiApertado())
        __delay_ms(PERIODO_DE_VARREDURA);

    while (leEntrada() != ' ') __delay_ms(PERIODO_DE_VARREDURA);
}

#define MODO_FACIL     0
#define MODO_DIFICIL   1

static unsigned char recordeDePontos[2]      = { 0, 0 };
static char          recordeDeIniciais[2][4] = { "---", "---" };

static const char *chaveDosPontos[2]   = { "pts_facil", "pts_dific" };
static const char *chaveDasIniciais[2] = { "ini_facil", "ini_dific" };

static void carregaRecordes(void) {
    nvs_handle_t caderneta;
    unsigned char modo;

    if (nvs_open("snake", NVS_READONLY, &caderneta) != ESP_OK) return;

    for (modo = 0; modo < 2; modo++) {
        size_t tamanho = sizeof recordeDeIniciais[modo];
        nvs_get_u8(caderneta, chaveDosPontos[modo], &recordeDePontos[modo]);
        nvs_get_str(caderneta, chaveDasIniciais[modo], recordeDeIniciais[modo], &tamanho);
    }

    nvs_close(caderneta);
}

static void salvaRecorde(unsigned char modo) {
    nvs_handle_t caderneta;

    if (nvs_open("snake", NVS_READWRITE, &caderneta) != ESP_OK) return;

    nvs_set_u8(caderneta, chaveDosPontos[modo], recordeDePontos[modo]);
    nvs_set_str(caderneta, chaveDasIniciais[modo], recordeDeIniciais[modo]);
    nvs_commit(caderneta);     /* so aqui os dados vao de fato para a flash */
    nvs_close(caderneta);
}


static void escreveNumeroDeTresDigitos(unsigned char valor) {
    lcdDado('0' + valor / 100);
    lcdDado('0' + (valor / 10) % 10);
    lcdDado('0' + valor % 10);
}


static void desenhaMenu(unsigned char opcaoSelecionada) {
    unsigned char modo;

    for (modo = 0; modo < 2; modo++) {
        lcdComando(modo == MODO_FACIL ? 0x80 : 0xC0);
        lcdDado(modo == opcaoSelecionada ? '>' : ' ');
        lcdEscreveTexto(modo == MODO_FACIL ? "Facil   " : "Dificil ");
        escreveNumeroDeTresDigitos(recordeDePontos[modo]);
        lcdDado(' ');
        lcdEscreveTexto(recordeDeIniciais[modo]);
    }
}


static unsigned char telaDeMenu(void) {
    unsigned char opcaoSelecionada = MODO_FACIL;

    lcdLimpa();
    desenhaMenu(opcaoSelecionada);
    (void) botaoFoiApertado();             /* descarta um aperto antigo */

    for (;;) {
        char entrada = leEntradaRecemDada();

        if (entrada == 'C' && opcaoSelecionada != MODO_FACIL) {
            opcaoSelecionada = MODO_FACIL;
            desenhaMenu(opcaoSelecionada);
            iniciaBipe(NOTA_MI5, 30);
        }
        else if (entrada == 'B' && opcaoSelecionada != MODO_DIFICIL) {
            opcaoSelecionada = MODO_DIFICIL;
            desenhaMenu(opcaoSelecionada);
            iniciaBipe(NOTA_MI5, 30);
        }
        else if (entrada == 'D' || botaoFoiApertado()) {
            iniciaBipe(NOTA_DO6, 60);
            return opcaoSelecionada;
        }

        __delay_ms(PERIODO_DE_VARREDURA);
        atualizaSom();
    }
}

static void telaDePausa(void) {
    buzzerCala();
    lcdLimpa();
    lcdComando(0x80);
    lcdEscreveTexto("     PAUSA");
    lcdComando(0xC0);
    lcdEscreveTexto(" aperte o botao");
    tocaNotaEEspera(NOTA_MI5, 40);

    while (!botaoFoiApertado()) __delay_ms(PERIODO_DE_VARREDURA);

    tocaNotaEEspera(NOTA_LA5, 40);
    lcdLimpa();
    esqueceOQueEstaNaTela();       /* o display nao mostra mais o tabuleiro */
}

static char letraSeguinte(char letra) {
    return (letra == 'Z') ? 'A' : letra + 1;
}

static char letraAnterior(char letra) {
    return (letra == 'A') ? 'Z' : letra - 1;
}


static void telaDeIniciais(unsigned char modo) {
    unsigned char posicao = 0;
    char *iniciais = recordeDeIniciais[modo];

    iniciais[0] = iniciais[1] = iniciais[2] = 'A';
    iniciais[3] = '\0';

    lcdLimpa();
    lcdComando(0x80);
    lcdEscreveTexto("NOVO RECORDE!");
    lcdComando(0x0F);                 /* cursor visivel e piscando */
    (void) botaoFoiApertado();        /* descarta um aperto antigo */

    while (posicao < 3) {
        char entrada;

        lcdComando(0xC0);
        lcdEscreveTexto("Iniciais: ");
        lcdEscreveTexto(iniciais);
        lcdComando(0xC0 + 10 + posicao);   /* poe o cursor na letra atual */

        do {
            entrada = leEntradaRecemDada();
            if (entrada == ' ' && botaoFoiApertado()) entrada = 'D';
            __delay_ms(PERIODO_DE_VARREDURA);
            atualizaSom();
        } while (entrada == ' ');

        if (entrada == 'C') {
            iniciais[posicao] = letraSeguinte(iniciais[posicao]);
            iniciaBipe(NOTA_MI5, 20);
        }
        else if (entrada == 'B') {
            iniciais[posicao] = letraAnterior(iniciais[posicao]);
            iniciaBipe(NOTA_MI5, 20);
        }
        else if (entrada == 'D') {
            posicao++;
            iniciaBipe(NOTA_LA5, 30);
        }
        else if (entrada == 'E' && posicao > 0) {
            posicao--;
            iniciaBipe(NOTA_DO5, 20);
        }
    }

    buzzerCala();
    lcdComando(0x0C);                 /* esconde o cursor de novo */
}


static void telaDeFim(unsigned char resultado, unsigned char pontuacao) {
    lcdLimpa();
    lcdComando(0x80);
    lcdEscreveTexto(resultado == FIM_POR_VITORIA ? "VOCE VENCEU!" : "FIM DE JOGO");

    lcdComando(0xC0);
    lcdEscreveTexto("Pontos: ");
    escreveNumeroDeTresDigitos(pontuacao);

    if (resultado == FIM_POR_VITORIA) {
        tocaNotaEEspera(NOTA_DO5,  120);
        tocaNotaEEspera(NOTA_MI5,  120);
        tocaNotaEEspera(NOTA_SOL5, 120);
        tocaNotaEEspera(NOTA_DO6,  260);
    } else {
        tocaNotaEEspera(NOTA_SOL4, 160);
        tocaNotaEEspera(NOTA_MI4,  160);
        tocaNotaEEspera(NOTA_DO4,  320);
    }

    esperaQualquerComando();
}

static unsigned char pontuacaoDaPartida;

static unsigned char jogaPartida(unsigned char modo) {
    unsigned char direcaoAtual  = DIRECAO_DIREITA;
    unsigned char direcaoPedida = DIRECAO_DIREITA;
    unsigned int  intervaloDoPasso = INTERVALO_INICIAL_MS;
    unsigned char resultado;

    pontuacaoDaPartida = 0;
    mostraNoPlacar(0);

    iniciaPartida();
    lcdLimpa();
    esqueceOQueEstaNaTela();
    lcdDesenhaTabuleiro();

    for (;;) {

        unsigned long inicioDoPasso = milissegundosDesdeOBoot;

        while (milissegundosDesdeOBoot - inicioDoPasso < intervaloDoPasso) {
            unsigned char novaDirecao = direcaoDaEntrada(leEntrada());

            if (novaDirecao != DIRECAO_NENHUMA &&
                novaDirecao != direcaoOposta[direcaoAtual])
                direcaoPedida = novaDirecao;

            if (botaoFoiApertado()) {
                telaDePausa();
                lcdDesenhaTabuleiro();
                inicioDoPasso = milissegundosDesdeOBoot;  /* recomeca o passo */
            }

            __delay_ms(PERIODO_DE_VARREDURA);
            atualizaSom();
        }

        direcaoAtual = direcaoPedida;
        resultado = executaUmPassoDoJogo(direcaoAtual, modo == MODO_DIFICIL);
        lcdDesenhaTabuleiro();

        if (resultado == PASSO_COMEU) {
            pontuacaoDaPartida++;
            mostraNoPlacar(pontuacaoDaPartida);
            iniciaBipe(NOTA_LA5, 40);

            if (intervaloDoPasso > INTERVALO_MINIMO_MS){
                intervaloDoPasso -= ACELERACAO_POR_FRUTA;
            }
                
        }

        if (resultado == FIM_POR_COLISAO || resultado == FIM_POR_VITORIA) {
            buzzerCala();
            return resultado;
        }
    }
}


void app_main(void) {
    esp_err_t erroDaFlash = nvs_flash_init();

    if (erroDaFlash == ESP_ERR_NVS_NO_FREE_PAGES ||
        erroDaFlash == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    portasIniciam();
    mostraNoPlacar(0);
    timerInicia();             /* daqui em diante o placar ja e multiplexado */
    buzzerInicia();
    joystickInicia();          /* mede o centro: nao mexa no joystick agora */
    botaoInicia();
    lcdInicia();
    lcdCriaCaracteresDoTabuleiro();
    carregaRecordes();

    for (;;) {
        unsigned char modo = telaDeMenu();
        unsigned char resultado = jogaPartida(modo);

        telaDeFim(resultado, pontuacaoDaPartida);

        if (pontuacaoDaPartida > recordeDePontos[modo]) {
            recordeDePontos[modo] = pontuacaoDaPartida;
            telaDeIniciais(modo);
            salvaRecorde(modo);
        }
    }
}