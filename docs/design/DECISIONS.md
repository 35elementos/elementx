# Decisões do dono (sobrepõem SPEC.md)

Lido por todo lote futuro. Onde isto conflitar com `SPEC.md` / `GLOBAL.md`, vale isto.

## 1. Acabamento visual: B + C
- Linhas e contornos: **hairline sólido de 1 px**, preto. Nada de dither/tracejado em linhas.
- Texto preto (sem cinzas para texto de conteúdo).
- **Sombra dura** só em elementos flutuantes (folhas, dock, popups, indicadores). Cartões planos não têm sombra.

## 2. Folha Fonte/Texto da leitura (redesenho, sem rolagem)
- Tudo cabe na tela **sem rolar**; altura da folha ≈ 52% da tela (416 px), para a página continuar visível acima.
- **Sem texto de prévia** ("Capitu olhou para mim…"): as mudanças já aparecem na página ao vivo.
- **Tamanho: só passos** A− / valor (ex. "100%") / A+. Sem slider de ajuste fino. Os passos seguem os tamanhos da fonte.
- **Fontes**: botões redondos pequenos numa linha, cada um com "Aa" desenhado **na própria fonte**; selecionada = preenchida de preto com "Aa" branco. Se não couberem (mais de 7), a linha pagina com setas, sem cortar chip. "Aa" vem de bitmaps embutidos (`tools/gen_font_chips.py` → `ExFontChips.cpp`); família desconhecida mostra as iniciais.
- Espaçamento, Alinhamento, Margens: controles segmentados só com ícones (3 opções). Leitura biônica: um interruptor compacto. Atalhos (Conforto/Compacto/Acessível) e Virada auto numa linha cada.
- Rotação e itens raros ficam atrás de **"Mais opções"** → Ajustes › Leitura. Nada some.
- **Sem piscar**: a folha não fecha. Mudanças são agrupadas (~600 ms após o último toque); o capítulo é repaginado uma vez e página + folha são redesenhadas juntas em **um único** refresh rápido (FAST). Um "…" aparece no canto da folha enquanto repagina.
- Teclas físicas: setas movem o foco entre os controles, Confirmar ativa, Voltar fecha a folha.

## 3. Gestos da página (leitura)
- **Pinça** (dois dedos, GT911 reporta multitoque): um passo de tamanho por gesto, aplicado quando os dedos levantam.
- **Arrastar na borda** (faixa de 26 px): direita = brilho, esquerda = temperatura; a luz muda ao vivo, a tela não é redesenhada a cada passo. O modo canhoto ainda não existe no firmware (itens "em breve"); quando existir, inverte as bordas.
