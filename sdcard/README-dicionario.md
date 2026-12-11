# Dicionário em português para o ElementX (cartão SD)

O dicionário **não vem dentro do firmware nem do pacote `sdcard/`**: ele é um arquivo
StarDict que você coloca no cartão (o verbete do Wikcionário em português tem dezenas de MB e
licença CC BY-SA, por isso não é distribuído junto). Sem ele, segurar uma palavra mostra
"Sem dicionário definido".

## Onde conseguir

- **reader-dict** (https://www.reader-dict.com): escolha o idioma *Português* e baixe o
  dicionário em formato **StarDict** (arquivo `.zip` com `.ifo`, `.idx`, `.dict.dz`
  e, quando houver, `.syn`). É o Wikcionário em português, atualizado com frequência.
- Outras opções (inglês-português etc.): WikDict (https://www.wikdict.com), em formato StarDict.

## Como instalar

1. Extraia o `.zip` no computador. Se o arquivo de índice vier como `.idx.gz`,
   descompacte-o (`gzip -d`): o `.idx` precisa estar **sem compressão**. O `.dict.dz` pode ficar como está.
2. Crie uma pasta no cartão, por exemplo `/dictionaries/portugues/`, e copie para ela os arquivos
   (`.idx`, `.dict.dz` ou `.dict`, `.ifo`, `.syn`). **Uma pasta por dicionário.**
   A pasta oculta `/.dictionaries/` também funciona.
3. Recoloque o cartão e ligue o aparelho. Se houver **um único** dicionário no cartão, ele é usado
   automaticamente na primeira consulta. Com vários, escolha em
   **Ajustes › Leitura › Ferramentas de leitura › Dicionário**.
4. Na primeira consulta aparece "Indexando dicionário…" por alguns segundos (cria arquivos
   `.qidx`/`.sidx` ao lado do dicionário); as próximas são instantâneas.

## Como usar

- **Segure uma palavra** na leitura: o cartão do dicionário abre sobre a página, com o verbete
  paginado (x/y) quando for longo. Botões: **Destacar** (marca o trecho), **Ver tudo**
  (tela cheia) e **Fechar**. Segurar uma palavra dentro do verbete consulta aquela palavra.
- Plurais e verbos comuns são reconhecidos (corações → coração, papéis → papel, falando → falar);
  formas irregulares dependem do índice de sinônimos (`.syn`) do dicionário.
- Cada consulta é salva em **Caixa de ferramentas › Destaques e vocabulário › Vocabulário**
  (desligue em Ajustes › Leitura › Ferramentas de leitura › Salvar palavras). No vocabulário,
  toque numa palavra para ver o verbete; segure para excluir ou exportar (Markdown / Anki).
  O histórico fica em `/Vocabulary.txt` na raiz do cartão.
