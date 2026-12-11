# Fontes de leitura para o ElementX (cartão SD)

Famílias incluídas (todas licença SIL OFL, veja `OFL.txt` em cada pasta):
**Newsreader** (padrão), **Garamond** (EB Garamond), **Baskerville** (Libre Baskerville) e **Libron**.
Cada uma traz regular, negrito, itálico e negrito-itálico, nos tamanhos
10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24, 27 e 31 pt (cobre 70% a 220% do tamanho padrão de 14 pt).
Cobertura: Latin básico, Latin-1, Latin Estendido-A e pontuação comum (português e línguas europeias).
Tamanho total: cerca de 17 MB.

## Como instalar

1. Desligue o aparelho (ou ejete o cartão) e conecte o cartão SD ao computador.
2. Copie a pasta `fonts` deste diretório para a **raiz** do cartão. O resultado deve ser:
   `/fonts/Newsreader/Newsreader_14.cpfont`, `/fonts/Libron/Libron_14.cpfont`, etc.
   (a pasta oculta `/.fonts` também é aceita). Não renomeie arquivos nem pastas.
   **Atualizando de um pacote antigo:** apague antes as pastas `Bitter`, `Playfair` e `Montserrat`
   de `/fonts` no cartão; o painel mostra todas as famílias que encontrar lá.
3. Recoloque o cartão e ligue o aparelho. As fontes são detectadas na inicialização.

Alternativa sem tirar o cartão: no aparelho abra a transferência por Wi-Fi (servidor web), vá à
página **Fontes** e envie os arquivos `.cpfont` de cada família (um envio por arquivo).
Copiar pelo cartão é bem mais rápido para o pacote completo.

## Como escolher a fonte

Com um livro aberto, toque no centro da tela, escolha **Fonte** (Aa) e toque numa fonte do
linha de chips (Baskerville, Garamond, Libron, Newsreader). Com o pacote instalado, a fonte
embutida do aparelho não aparece na linha; ela continua como reserva quando nada foi escolhido. O tamanho
(70% a 220%) é ajustado no mesmo painel.

Se a Newsreader estiver instalada, ela passa a ser a fonte de leitura na primeira inicialização
após a instalação; escolhas posteriores são respeitadas. Sem as fontes no cartão, o aparelho
continua usando a fonte embutida.

## Como foram geradas

Newsreader e EB Garamond: repositório google/fonts, instanciadas nos pesos 400/700 (Newsreader
com opsz 16). Libre Baskerville: repositório impallari/Libre-Baskerville (arquivos estáticos; a
pasta se chama "Baskerville" porque "Libre Baskerville" é nome reservado da licença). Libron:
repositório nicoverbruggen/ebook-fonts (versão 0.24, derivada da Newsreader). Todas convertidas
com `lib/EpdFont/scripts/fontconvert_sdcard.py` (bitmaps 2 bits), intervalos
`ascii,(0x00a0-0x017f),punctuation,(0x20ac-0x20ac),(0x2212-0x2212)`.
