# Fontes de leitura para o ElementX (cartão SD)

Famílias incluídas (todas licença SIL OFL, veja `OFL.txt` em cada pasta):
duas serifadas, **Libron** (padrão) e **Garamond** (EB Garamond), e duas sem serifa, **Inter** e **Montserrat**.
Cada uma traz regular, negrito, itálico e negrito-itálico, nos tamanhos
10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24, 27 e 31 pt (cobre 70% a 220% do tamanho padrão de 14 pt).
Cobertura: Latin básico, Latin-1, Latin Estendido-A e pontuação comum (português e línguas europeias).
Tamanho total: cerca de 16 MB.

## Como instalar

1. Desligue o aparelho (ou ejete o cartão) e conecte o cartão SD ao computador.
2. Copie a pasta `fonts` deste diretório para a **raiz** do cartão. O resultado deve ser:
   `/fonts/Libron/Libron_14.cpfont`, `/fonts/Inter/Inter_14.cpfont`, etc.
   (a pasta oculta `/.fonts` também é aceita). Não renomeie arquivos nem pastas.
   **Atualizando de um pacote antigo:** apague antes de `/fonts` no cartão as pastas que não
   estão neste pacote (`Newsreader`, `Baskerville`, `Bitter`, `Playfair`); o painel mostra todas as famílias que
   encontrar lá. Quem lia com a Newsreader passa automaticamente para a Libron (derivada dela).
3. Recoloque o cartão e ligue o aparelho. As fontes são detectadas na inicialização.

Alternativa sem tirar o cartão: no aparelho abra a transferência por Wi-Fi (servidor web), vá à
página **Fontes** e envie os arquivos `.cpfont` de cada família (um envio por arquivo).
Copiar pelo cartão é bem mais rápido para o pacote completo.

## Como escolher a fonte

Com um livro aberto, toque no centro da tela, escolha **Fonte** (Aa) e toque numa fonte do
linha de chips (Garamond, Inter, Libron, Montserrat). Com o pacote instalado, a fonte
embutida do aparelho não aparece na linha; ela continua como reserva quando nada foi escolhido. O tamanho
(70% a 220%) é ajustado no mesmo painel.

Se a Libron estiver instalada, ela passa a ser a fonte de leitura na primeira inicialização
após a instalação; escolhas posteriores são respeitadas. Sem as fontes no cartão, o aparelho
continua usando a fonte embutida.

## Como foram geradas

EB Garamond: repositório google/fonts, instanciada nos pesos 400/700. Libron: repositório
nicoverbruggen/ebook-fonts (versão 0.24, derivada da Newsreader). Inter: rsms/inter versão 4.1 (arquivos
estáticos de `extras/ttf`). Montserrat: repositório google/fonts. Todas convertidas
com `lib/EpdFont/scripts/fontconvert_sdcard.py` (bitmaps 2 bits), intervalos
`ascii,(0x00a0-0x017f),punctuation,(0x20ac-0x20ac),(0x2212-0x2212)`.

## Gerenciar fontes (Wi-Fi)

Em **Texto e fontes → Gerenciar fontes** o aparelho se conecta ao Wi-Fi e baixa fontes do catálogo
on-line do CrossPoint (mais de 60 famílias, 2 a 6 MB cada; algumas asiáticas passam de 50 MB). É
opcional: o pacote deste diretório já traz as quatro fontes do ElementX. Se o download falhar, copie
as fontes pelo cartão (passo a passo acima).
