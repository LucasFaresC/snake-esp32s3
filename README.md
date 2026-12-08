# Snake no ESP32-S3

Jogo da Cobrinha para o **ESP32-S3 (N16R8)**, feito para a disciplina EC45C – Sistemas Microcontrolados (UTFPR-CP).

- Tabuleiro de 16x4 casas desenhado no **LCD 16x2** (cada caractere vira duas casas, com caracteres personalizados na CGRAM)
- Placar em tempo real num **display de 7 segmentos de 4 dígitos**, multiplexado por timer
- Controle por **joystick analógico** (A/D) ou **D-pad** (teclado matricial 2x2)
- Botão do joystick por **interrupção externa** (iniciar / pausar)
- Sons no **buzzer** por PWM (LEDC)
- **Recordes com iniciais** salvos na memória não volátil (NVS)
- Modos **Fácil** (a cobra atravessa a borda) e **Difícil** (a borda mata)

O projeto roda tanto na placa real quanto no simulador **Wokwi**, dentro do VS Code.

---

## Sumário

1. [O que você precisa](#1-o-que-você-precisa)
2. [Instalando o VS Code e as extensões](#2-instalando-o-vs-code-e-as-extensões)
3. [Instalando o ESP-IDF](#3-instalando-o-esp-idf)
4. [Baixando e compilando o projeto](#4-baixando-e-compilando-o-projeto)
5. [Rodando no simulador Wokwi](#5-rodando-no-simulador-wokwi)
6. [Gravando na placa real](#6-gravando-na-placa-real)
7. [Como jogar](#7-como-jogar)
8. [Ligações (pinagem)](#8-ligações-pinagem)
9. [Estrutura do projeto](#9-estrutura-do-projeto)
10. [Problemas comuns](#10-problemas-comuns)

---

## 1. O que você precisa

| Item | Versão usada |
| --- | --- |
| [VS Code](https://code.visualstudio.com/) | qualquer recente |
| ESP-IDF | **v5.5.x** (testado na v5.5.6) |
| Git | qualquer recente |
| Python | 3.9 ou mais novo (o instalador do ESP-IDF cuida disso) |
| Conta no [wokwi.com](https://wokwi.com) | gratuita, só para o simulador |

Funciona em Linux, Windows e macOS. Os comandos abaixo são de Linux; as diferenças para Windows estão indicadas.

## 2. Instalando o VS Code e as extensões

Ao abrir a pasta do projeto no VS Code, ele mostra **"Este workspace tem extensões recomendadas"** — clique em **Instalar todas**. Elas estão listadas em [`.vscode/extensions.json`](.vscode/extensions.json):

| Extensão | Para que serve |
| --- | --- |
| [ESP-IDF](https://marketplace.visualstudio.com/items?itemName=espressif.esp-idf-extension) (`espressif.esp-idf-extension`) | compilar, gravar e monitorar a serial |
| [Wokwi Simulator](https://marketplace.visualstudio.com/items?itemName=wokwi.wokwi-vscode) (`wokwi.wokwi-vscode`) | simular o circuito inteiro |
| [C/C++](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools) (`ms-vscode.cpptools`) | autocompletar e navegação no código |
| [CMake Tools](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cmake-tools) (`ms-vscode.cmake-tools`) | suporte ao CMake usado pelo ESP-IDF |

Se preferir pelo terminal:

```bash
code --install-extension espressif.esp-idf-extension
code --install-extension wokwi.wokwi-vscode
code --install-extension ms-vscode.cpptools
code --install-extension ms-vscode.cmake-tools
```

## 3. Instalando o ESP-IDF

Escolha **um** dos dois caminhos.

### Opção A – pela extensão (mais fácil)

1. No VS Code, aperte `F1` e rode **`ESP-IDF: Configure ESP-IDF Extension`**.
2. Escolha **Express**.
3. Em *Select ESP-IDF version*, escolha **v5.5.x** (a mais recente da série 5.5).
4. Deixe as pastas padrão e clique em **Install**. Demora alguns minutos: ele baixa o ESP-IDF, o compilador Xtensa e o Python.

### Opção B – pelo terminal

**Linux** – instale as dependências do sistema (Ubuntu/Debian):

```bash
sudo apt-get install git wget flex bison gperf python3 python3-pip python3-venv \
     cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0
```

Depois baixe e instale o ESP-IDF só para o ESP32-S3:

```bash
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh esp32s3
```

Em todo terminal novo em que for compilar, ative o ambiente:

```bash
. ~/esp/esp-idf/export.sh
```

> **Windows:** use o [ESP-IDF Tools Installer](https://dl.espressif.com/dl/esp-idf/) (escolha a v5.5.x). Ele cria um atalho *"ESP-IDF 5.5 CMD"* que já abre o terminal com o ambiente ativado.

> **Linux – acesso à porta serial:** para gravar na placa sem `sudo`, adicione seu usuário ao grupo `dialout` e faça logout/login:
> ```bash
> sudo usermod -aG dialout $USER
> ```

## 4. Baixando e compilando o projeto

```bash
git clone https://github.com/LucasFaresC/snake-esp32s3.git
cd snake-esp32s3
code .
```

Para compilar, use **um** destes:

- **VS Code:** clique no ícone 🔧 *Build* na barra de baixo (ou `F1` → `ESP-IDF: Build your Project`).
- **Terminal** (com o `export.sh` ativado):
  ```bash
  idf.py build
  ```

O alvo (`esp32s3`) e as configurações já vêm no `sdkconfig` do repositório, então não precisa rodar `set-target` nem `menuconfig`.

Ao final aparecem `build/snake.elf` e `build/flasher_args.json` — são esses arquivos que o Wokwi usa.

> **Importante:** o projeto usa `CONFIG_FREERTOS_HZ=1000` (já configurado no `sdkconfig` e no `sdkconfig.defaults`). Com o padrão de 100 Hz, os atrasos menores que 10 ms do LCD virariam zero e o display não inicializaria direito.

## 5. Rodando no simulador Wokwi

O circuito completo está em [`diagram.json`](diagram.json) e a ligação com o firmware em [`wokwi.toml`](wokwi.toml).

### Primeira vez: ativar a licença (grátis)

1. `F1` → **`Wokwi: Request a New License`**.
2. O navegador abre o site do Wokwi; entre com sua conta e clique em **Get Your License**.
3. O navegador devolve para o VS Code e a licença é ativada. Ela vale por 30 dias; depois é só repetir o passo.

### Rodar a simulação

1. Compile o projeto (passo 4). **O Wokwi não compila sozinho**: sempre que mudar o código, compile de novo.
2. Abra o arquivo `diagram.json` para ver o circuito.
3. `F1` → **`Wokwi: Start Simulator`**.

O que é simulado:

| Peça | Como usar no simulador |
| --- | --- |
| LCD 16x2 | só olhar |
| Placar 7 segmentos | só olhar |
| Buzzer | **toca som de verdade** (clique uma vez dentro da simulação se o navegador bloquear o áudio) |
| Joystick | clique nas **setas** que aparecem sobre ele para mover; clique no **centro** para apertar o botão (SW). Ou clique no joystick e use as **setas do teclado** + **espaço** |
| D-pad | teclas **W A S D** (com a simulação em foco) ou clique nos botões |

> Não mexa no joystick nos primeiros instantes: o programa mede a posição central dele ao ligar.

No simulador o placar não tem transistores (o Wokwi não tem BC547), então cada dígito vai direto ao pino do ESP32. Por isso o código vem com `PLACAR_COM_TRANSISTORES 0` — veja a seção 6 para a placa real.

## 6. Gravando na placa real

### Ajuste antes de gravar

No topo de [`main/snake.c`](main/snake.c) há três opções de montagem:

| Opção | Wokwi | Placa real |
| --- | --- | --- |
| `PLACAR_COM_TRANSISTORES` | `0` | `0` com o dígito ligado direto ao GPIO (montagem atual); `1` só se usar um BC547 por dígito |
| `JOYSTICK_X_CRESCE_PARA_ESQUERDA` | `1` | `0` com o HW-504 em pé, pinos para baixo |
| `JOYSTICK_Y_CRESCE_PARA_CIMA` | `1` | `1` |
| `JOYSTICK_EIXOS_TROCADOS` | `0` | `1` com o HW-504 em pé, pinos para baixo |

O código vem com os valores da placa real (joystick em pé). Para o Wokwi, use `1`, `1` e `0`. Para descobrir os valores de outra montagem, ponha `LOG_DO_JOYSTICK` em `1`: a serial mostra a leitura dos dois eixos a cada mudança de direção.

Se a cobra andar ao contrário num eixo, troque o valor daquele eixo.

### Gravar

1. Ligue a placa pela porta USB marcada **UART** (ou **COM**).
2. **VS Code:** escolha a porta no ícone 🔌 da barra de baixo e clique em 🔥 *Flash* (ou *Build, Flash and Monitor*).
   **Terminal:**
   ```bash
   idf.py -p /dev/ttyUSB0 flash monitor     # Windows: -p COM3
   ```
3. Para sair do monitor serial: `Ctrl + ]`.

Se a gravação não começar, segure o botão **BOOT**, aperte e solte **RST**, e solte o **BOOT**.

## 7. Como jogar

| Tela | Comandos |
| --- | --- |
| **Menu** | cima/baixo escolhem *Fácil* ou *Difícil*; direita ou botão do joystick começa |
| **Jogo** | direções movem a cobra; botão do joystick **pausa** e continua |
| **Fim de jogo** | qualquer comando volta |
| **Novo recorde** | cima/baixo trocam a letra, direita (ou botão) avança, esquerda volta |

- **Fácil:** a cobra atravessa a borda e reaparece do outro lado.
- **Difícil:** encostar na borda termina a partida.
- Cada fruta vale 1 ponto e deixa o jogo um pouco mais rápido.
- O melhor placar de cada modo fica gravado com as iniciais e aparece no menu (na placa real ele sobrevive ao desligar; no Wokwi a memória zera a cada simulação).

## 8. Ligações (pinagem)

### LCD 16x2 (modo 4 bits)

| LCD | ESP32-S3 |
| --- | --- |
| VSS, RW, V0 | GND (RW no GND: só escrevemos, nunca lemos) |
| VDD | 5V |
| RS | GPIO1 |
| E | GPIO2 |
| D4 / D5 / D6 / D7 | GPIO42 / GPIO41 / GPIO40 / GPIO39 |
| A (luz de fundo) | 5V por resistor de 220 Ω |
| K | GND |

### Placar – 7 segmentos, 4 dígitos, catodo comum

| Segmento | A | B | C | D | E | F | G |
| --- | --- | --- | --- | --- | --- | --- | --- |
| GPIO (via **1 kΩ**) | 7 | 15 | 16 | 17 | 18 | 8 | 9 |

| Dígito | DIG1 (milhar) | DIG2 | DIG3 | DIG4 (unidade) |
| --- | --- | --- | --- | --- |
| GPIO | 10 | 11 | 12 | 13 |

Sem transistores: cada GPIO de dígito vai **direto** no catodo do dígito (pinos 12, 9, 8 e 6 do display de 12 pinos). Como o pino do dígito recebe a corrente de todos os segmentos acesos, os resistores dos segmentos são de **1 kΩ** (no máximo ~10 mA por pino). Com 220 Ω seriam ~45 mA num pino só, acima do que o ESP32-S3 aguenta com folga. Se o display ficar fraco, dá para descer até 680 Ω.

### Joystick HW-504 (alimentado em **3,3 V**, nunca em 5 V)

| Joystick | ESP32-S3 |
| --- | --- |
| VCC | 3V3 |
| GND | GND |
| VRx | GPIO4 (ADC1 canal 3) |
| VRy | GPIO5 (ADC1 canal 4) |
| SW | GPIO6 (pull-up interno, interrupção na borda de descida) |

### D-pad – teclado matricial 2x2

|  | Coluna 0 (GPIO38) | Coluna 1 (GPIO48) |
| --- | --- | --- |
| **Linha 0 (GPIO47)** | ESQUERDA | CIMA |
| **Linha 1 (GPIO21)** | BAIXO | DIREITA |

As linhas são saídas em dreno aberto e as colunas entradas com pull-up interno.

### Buzzer

| Buzzer | ESP32-S3 |
| --- | --- |
| + | GPIO14 (PWM do LEDC; na placa real, por um transistor) |
| − | GND |

## 9. Estrutura do projeto

```
.
├── main/
│   ├── snake.c            # todo o código do jogo
│   └── CMakeLists.txt
├── CMakeLists.txt         # projeto ESP-IDF
├── sdkconfig              # configuração completa (alvo esp32s3, FreeRTOS a 1000 Hz)
├── sdkconfig.defaults     # o mínimo, caso o sdkconfig seja regerado
├── diagram.json           # circuito do Wokwi
├── wokwi.toml             # diz ao Wokwi onde está o firmware compilado
└── .vscode/
    ├── extensions.json    # extensões recomendadas
    ├── settings.json
    └── c_cpp_properties.json
```

## 10. Problemas comuns

**O Wokwi diz que não encontrou o firmware (`build/flasher_args.json`).**
Você ainda não compilou. Rode `idf.py build` (ou o 🔧 do VS Code) e inicie a simulação de novo.

**Mudei o código e a simulação não mudou.**
O Wokwi só lê o que já foi compilado. Compile de novo e reinicie o simulador.

**`idf.py: command not found`.**
O ambiente do ESP-IDF não está ativo nesse terminal. Rode `. ~/esp/esp-idf/export.sh` (no Windows, use o atalho *ESP-IDF CMD*).

**O LCD fica só com quadrados ou em branco.**
Confira se está usando o `sdkconfig` do repositório (`CONFIG_FREERTOS_HZ=1000`). Se você regerou o `sdkconfig`, apague-o e compile de novo: o `sdkconfig.defaults` traz a configuração certa. Na placa real, confira também o contraste (V0).

**O placar mostra dígitos trocados ou fantasmas na placa real.**
Confira `PLACAR_COM_TRANSISTORES`: `1` com BC547, `0` com o dígito ligado direto ao pino.

**A cobra anda ao contrário com o joystick.**
Troque `JOYSTICK_X_CRESCE_PARA_ESQUERDA` ou `JOYSTICK_Y_CRESCE_PARA_CIMA` no topo do `snake.c`.

**Sem permissão na porta serial (Linux).**
`sudo usermod -aG dialout $USER` e faça logout/login.

---

## Autores

| Nome | RA |
| --- | --- |
| Lucas Fares Correa Auad Pereira | 2706652 |
| Daniella Lima de Oliveira | 2678080 |

EC45C – Sistemas Microcontrolados – UTFPR-CP
