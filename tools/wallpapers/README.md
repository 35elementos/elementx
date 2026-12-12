# Loja de papéis de parede

O aparelho (Papéis de parede › Minhas imagens › Loja) lê o catálogo publicado no ramo `gh-pages`:

```
https://raw.githubusercontent.com/35elementos/elementx/gh-pages/wallpapers/catalog.txt
```

## Adicionar imagens

1. Ponha as imagens (JPG, PNG ou WEBP, de preferência verticais) numa pasta. O nome do arquivo vira o título:
   `Noite_dourada.jpg` aparece como "Noite dourada".
2. Com o ramo `gh-pages` num diretório (por exemplo, `git worktree add ../site gh-pages`), rode:

   ```
   python3 tools/wallpapers/add_wallpapers.py <pasta das imagens> ../site
   ```

3. Faça commit e push do `gh-pages`. Pronto: a loja do aparelho e a vitrine do site mostram as imagens novas, sem
   atualizar o firmware.

O script gera, para cada imagem: `wallpapers/full/<id>.bmp` (480x800, 256 tons de cinza, o que a tela de bloqueio
mostra), `wallpapers/thumb/<id>.bmp` (136x226, miniatura da loja) e `wallpapers/preview/<id>.jpg` (vitrine do site),
e acrescenta `<id><TAB><título>` em `wallpapers/catalog.txt`. Use `--replace` para refazer uma imagem já publicada.

A foto só é recortada (centro, formato 3:5 da tela), redimensionada e passada para preto e branco: sem
contraste, nitidez ou pontilhado no arquivo. Quem converte os 256 tons para o que a tela mostra é o aparelho, na
hora de exibir, com difusão de erro (granulado fino, transições suaves).

Só entram imagens próprias do ElementX (do dono do projeto); nada baixado da internet.
