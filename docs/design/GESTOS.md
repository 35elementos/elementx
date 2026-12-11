# Mapa de gestos do ElementX

Fonte única no código: `src/GestureMap.h` (geometria inteira sobre a largura/altura **lógicas** da tela girada; vale igual em retrato, 90° e 270°). Testes: `test/gesture_map`, `test/corner_bookmark`. `W` e `H` abaixo são a largura e a altura lógicas (retrato 480x800, paisagem 800x480).

## Zonas (coordenadas lógicas)

| Gesto | Zona de início | Observações |
|---|---|---|
| Toque no canto (marcador estilo Kindle) | `x >= W-80` e `y < 80` (quadrado de 80 px) | Sempre ativo. Vence links e qualquer outro gesto nessa área. |
| Puxar do topo (barra rápida) | `y <= 0,14·H`, **exceto** o canto acima | Arrasto para baixo, eixo vertical dominante. Nunca começa no canto do marcador. |
| Arrasto de borda: brilho / temperatura | faixa de 26 px na borda direita (brilho) ou esquerda (temperatura; troca com "Inverter bordas"), `96 <= y < H-100` (nunca chega ao canto nem ao rodapé) | Não invade a banda do puxar-do-topo nem a de baixo. |
| Pinça | dois dedos, em qualquer lugar | Ajusta o tamanho do texto (um degrau; dois se a pinça for grande). |
| Toque longo em palavra | qualquer ponto do texto, fora do canto | Abre o cartão do dicionário direto. |
| Deslizar PARA CIMA a partir da faixa de baixo | começa em `y >= H-80`, curso vertical >= 40 px e `subida >= 2·|dx|` | Abre a folha de texto ("Aa") direto; deslizar para baixo fecha. Tocar embaixo NÃO abre mais: vira página normal. Em placas sem tecla Home o gesto vence o "Home por deslize de baixo" (só dentro dos 80 px). |
| Toque no centro | `22–78 % de W` e `12–88 % de H` | Abre o menu de toque. |
| Toque / deslize de página | resto da tela; deslizar horizontal | Virar página (esquerda/direita conforme "Toque inverso"). |
| Deslizar a folha para baixo | sobre a folha de texto aberta | Fecha a folha. |
| Toque fora de folha/cartão | fora do painel aberto | Fecha o painel (folhas, barra rápida, cartão do dicionário). |
| Deslizar para cima | com a barra rápida aberta | Fecha a barra rápida. |

## Ordem de prioridade (o primeiro que casa vence)

1. Pinça (multitoque).
2. Puxar do topo (barra rápida), excluído o canto.
3. Toque no canto (marcador).
4. Arrasto de borda (luz).
5. Toque longo em palavra.
6. Deslizar para cima da faixa de baixo (folha de texto).
7. Toque no centro (menu).
8. Toque/deslize de página (e links, que ficam abaixo do canto).

Implementação: `gesture::classifyTap` (zona de um toque), `gesture::classifyDragStart` / `gesture::pullDownMayStart` / `gesture::edgeLightStart` (zona de início de arrasto). `MappedInputManager::wasTopEdgeDownSwipe`, `ReaderUtils::trackEdgeLight` e o laço do leitor (`EpubReaderActivity::loop`) consultam essas funções; ninguém mais define zonas.
