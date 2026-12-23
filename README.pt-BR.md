<p align="center"><img src="images/logo.png" alt="Castlevania III - The Prophecy of Blood"></p>

<p align="center"><a href="README.md">Read in English</a> · <a href="https://prophecyofblood.pages.dev/">Site</a> · <a href="../../releases/latest">Download</a></p>

**Castlevania III - The Prophecy of Blood** é um hack completo de *Castlevania III: Dracula's Curse* (NES), com uma história nova e elementos dos dois primeiros jogos do NES dentro do terceiro.

Em 1476, Trevor Belmont parte para enfrentar Drácula com lembranças de uma batalha que ainda não lutou. Acordado, atravessa a Transilvânia pelas fases do Castlevania III. Dormindo, explora um castelo feito com as fases do primeiro Castlevania.

| | | |
|---|---|---|
| ![Floresta](images/1-forest.png) | ![Cavernas](images/2-caverns.png) | ![Estátuas](images/3-statues.png) |
| ![Cidade afundada](images/5-sunken-city.png) | ![Pântano](images/6-swamp.png) | ![A Morte no cemitério](images/7-graveyard.png) |
| ![Slots](images/4-slots.png) | ![Mapa](images/8-map.png) | ![Capela](images/9-chapel.png) |

## O que há de novo

A jogabilidade original continua intacta: movimento, pulos, armas, fases e caminhos funcionam como sempre. Em volta disso:

- Fases baseadas no primeiro Castlevania, entre as do Castlevania III
- Sypha, Grant e Alucard podem viajar juntos com Trevor; SELECT troca de herói
- Personagens para conversar e cenários inspirados no Castlevania II
- Salas novas e telas pintadas que usam os atributos estendidos do MMC5
- 5 relíquias, 20 livros e 30 artefatos para encontrar
- Três slots com gravação automática e um mapa para voltar às fases vencidas
- Português e inglês, escolhidos ao ligar

## Download

Está tudo na [página de Releases](../../releases/latest). **Nenhuma ROM está incluída.** Você precisa da sua `Castlevania III - Dracula's Curse (USA).nes` (CRC32 `ED2465BE` sem cabeçalho, `7CC9C669` com cabeçalho).

| Arquivo | Para |
|---|---|
| `...-Mac.zip` | macOS 13 ou mais novo, Apple Silicon e Intel |
| `...-Windows.zip` | Windows 64 bits |
| `...-Linux.zip` | **Beta.** Linux 64 bits (x86_64), de 2022 em diante |
| `...-Patch-IPS-BPS.zip` | Emuladores e flash carts |

Os apps pedem a sua ROM uma vez, conferem, aplicam o patch e abrem o jogo. Funcionam com teclado e controles USB, têm filtros de vídeo e tela cheia.

**Linux (beta):** extraia o ZIP e abra o `.AppImage`. Se não abrir, permita que ele seja executado como programa nas propriedades do arquivo. Só foi testado em máquina virtual, ainda não em um PC de verdade nem no Steam Deck, então [relatos](../../issues) são muito bem-vindos.

**Usando o patch:** aplique o `.bps` com o [Rom Patcher JS](https://www.marcrobledo.com/RomPatcher.js/) ou o Floating IPS. O jogo usa o mapper 5 (MMC5) com 1 MB de PRG + 1 MB de CHR e precisa de um emulador com bom suporte ao MMC5, como Mesen ou Nestopia. No console, use um EverDrive N8 Pro; o EverDrive N8 original não aceita um jogo desse tamanho.

## Sobre a trilha japonesa

O *Akumajou Densetsu* usa o chip VRC6 da Konami para os canais extras de som, enquanto este hack é feito sobre o MMC5, o chip da versão americana, do qual as novas telas pintadas dependem. Um cartucho usa um ou outro, nunca os dois, então a música japonesa não pode ser adicionada. A trilha original americana foi mantida.

## Achou um bug?

Abra uma [issue](../../issues) com a fase que aparece no alto da tela (por exemplo, `BLK 3-0A`), o que aconteceu, onde você está jogando e um print. Um save state do seu emulador ajuda muito. Não anexe ROMs.

## Código

[`apps/`](apps) tem o código dos apps de Mac, Windows e Linux. O código do hack não é publicado porque contém material dos jogos originais.

## Créditos

Ideia, história, direção e testes: **GUGASP** (Brasil). Feito com ajuda de IA no código e nas telas pintadas, e jogado por cerca de 90 horas antes do lançamento. Achou um bug? [Conte para a gente](../../issues).

Emulação nos apps: [Nestopia](https://github.com/libretro/nestopia) (GPL-2.0).

Projeto de fã, sem ligação com a Konami. Castlevania é marca da Konami.
