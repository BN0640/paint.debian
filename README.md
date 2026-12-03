<div align="center">

<img src="docs/icone.svg" alt="Ícone do paint.debian" width="112">

# paint.debian

**Editor de imagens para Debian com a cara, as ferramentas e os atalhos do paint.net.**

Escrito do zero em C++17 e Qt 6. Interface em inglês.

[![build](https://github.com/BN0640/paint.debian/actions/workflows/build.yml/badge.svg)](https://github.com/BN0640/paint.debian/actions/workflows/build.yml)
[![release](https://img.shields.io/github/v/release/BN0640/paint.debian?label=vers%C3%A3o)](https://github.com/BN0640/paint.debian/releases/latest)
[![licença: MIT](https://img.shields.io/badge/licen%C3%A7a-MIT-blue.svg)](LICENSE)
![Debian 13](https://img.shields.io/badge/Debian-13%20trixie-A81D33?logo=debian&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white)

[Instalar](#instalar) · [Recursos](#recursos) · [Compilar](#compilar) · [Diferenças do paint.net](#diferenças-em-relação-ao-paintnet)

<img src="docs/captura.png" alt="Captura de tela do paint.debian" width="860">

</div>

## Instalar

Baixe o `.deb` da [versão mais recente](https://github.com/BN0640/paint.debian/releases/latest) e instale:

```bash
sudo apt install ./paint-debian_*_amd64.deb
```

Ele aparece no menu de aplicativos como **paint.debian**. Para remover: `sudo apt remove paint-debian`.

## Recursos

- **19 ferramentas:** seleções (retângulo, laço, elipse e varinha), mover pixels e mover seleção, balde, gradiente, pincel, borracha, lápis, conta-gotas, carimbo, recolorir, texto, linha/curva, 29 formas, zoom e mão.
- **Edição ao vivo:** formas, linhas, gradientes, texto, balde e varinha continuam ajustáveis até você clicar em **Finish**. O Ctrl+Z desfaz um ajuste por vez.
- **Camadas** com 14 modos de mesclagem, opacidade, arrastar para reordenar e Rotate / Zoom.
- **13 ajustes e 40 efeitos**, com prévia ao vivo na imagem, limitada à seleção.
- **Janelas flutuantes** Tools, History, Layers e Colors (F5 a F8), que grudam nas bordas e guardam a posição.
- **Várias imagens abertas**, com miniaturas no topo. Arraste uma miniatura para reordenar, ou clique com o botão direito para ordenar por nome, pasta, data ou tamanho. Abrir um arquivo reaproveita a janela que já está aberta.
- **Macros:** **Macros > Record Macro** (Ctrl+Alt+R) grava comandos de menu, ajustes, efeitos, propriedades de camada, copiar e colar (na posição final, depois de arrastar), mover pixels ou a seleção, e seleções retangulares. Cada macro salva vira um item do menu com atalho Ctrl+Alt+1 a 9 e um único passo no histórico.
- **Ctrl+S sem perguntas:** grava por cima com as últimas opções do formato. As opções (qualidade do JPEG etc.) aparecem só no **Save As**.
- **Só seleções não contam como edição:** selecionar, inverter ou tirar a seleção não marca a imagem como não salva.
- **Temas** claro e escuro, réguas, grade de pixels e unidades em px, in e cm.
- **Formatos:** PNG, JPEG, BMP, GIF, TIFF, WebP, TGA, ICO, AVIF, JPEG XL, HEIC e outros, conforme os plugins do Qt instalados. Para manter as camadas, salve em **OpenRaster (.ora)**, que também abre no GIMP e no Krita.

Os atalhos estão no botão de ajuda (F1).

## Linha de comando

Com `-c` (comando) ou `-m` (macro), o paint.debian edita os arquivos e salva, sem abrir janela:

```bash
paint-debian -c "resize 50%" -c 'effect "Gaussian Blur" radius=4' -o pequenas/ *.jpg
paint-debian -c "rotate 90; flip horizontal" -o virada.png foto.png
paint-debian -m "Minha macro" --in-place foto.png
paint-debian -c "crop 0 0 800 600" -o recorte.jpg --save-option quality=85 foto.png
paint-debian -c "saturation 130; hue 15; brightness 10; contrast 5" -o vivas/ *.jpg
paint-debian -c "layer-import logo.png 20 20; opacity 60; layer-props blend=multiply" -o com-logo.ora foto.png
paint-debian -c "select 0 0 400 300; copy; paste-layer 400 0 name=Copia; alpha 50" -o montagem.png foto.png
```

Além de redimensionar, recortar, girar e virar, há comandos para camadas (`layer-add`, `layer-import`, `layer-select`, `layer-move`, `layer-props` com nome, opacidade, modo de mesclagem e visibilidade), área de transferência (`copy`, `cut`, `paste`, `paste-layer`), cores (`hue`, `saturation`, `lightness`, `brightness`, `contrast`) e transparência (`opacity` da camada, `alpha` dos pixels). Qualquer efeito também vale como comando, como `gaussian-blur radius=4` ou `sepia`.

`--list-commands` mostra os comandos, `--list-effects` os efeitos com seus parâmetros e `--list-macros` as macros salvas. Uma macro é um arquivo de texto com um comando por linha, em `~/.local/share/paint-debian/macros/<nome>.macro` (**Macros > Open Macros Folder**). Dá para editá-la à mão ou passar o caminho de qualquer arquivo assim em `-m`.

## Diferenças em relação ao paint.net

- Não abre nem salva `.pdn`, e não usa plugins `.dll`.
- Os efeitos foram reimplementados. O resultado é parecido, mas não idêntico pixel a pixel.
- Ao abrir, as cores são convertidas para sRGB e editadas em 8 bits por canal. Ao salvar, metadados como EXIF e o perfil de cor não são mantidos.
- De um GIF animado, só o primeiro quadro é aberto.
- O histórico usa até 1,5 GB de memória; passando disso, os passos mais antigos são descartados.
- Não tem Acquire (scanner).

## Compilar

Com os pacotes do sistema:

```bash
sudo apt install g++ make qt6-base-dev
```

Ou sem sudo, só com os cabeçalhos extraídos em `.build-deps/` (o `g++` e o `make` ainda precisam estar instalados):

```bash
tools/fetch-build-deps.sh
```

Depois:

```bash
make -j$(nproc)
build/paint-debian
```

| Comando | O que faz |
| --- | --- |
| `make check` | Roda os testes, sempre headless (não abre janelas na tela) |
| `make deb` | Gera o pacote em `dist/` |
| `build/tests bench` | Roda os testes e mede o desempenho em 4000×3000 |

## Código

| Arquivo | Conteúdo |
| --- | --- |
| `src/core` | Mesclagem, seleção, documento, histórico por blocos e redimensionamento |
| `src/effects` | Catálogo de ajustes e efeitos, e execução em segundo plano |
| `src/tools` | Ferramentas e formas |
| `src/canvas` | Zoom, rolagem, réguas e desenho na tela |
| `src/panels` | Janelas flutuantes, cores e miniaturas |
| `src/optionsbar` | Barra de opções da ferramenta |
| `src/dialogs` | Diálogos, inclusive os de efeitos, gerados a partir dos parâmetros |
| `src/modal` | Diálogos que bloqueiam a janela sem o KWin escurecer a imagem |
| `src/fileio` | Formatos, OpenRaster, ZIP e GIF |
| `src/mainwindow` | Menus, atalhos e ações |
| `src/app`, `src/icons` | Opções, tema e ícones em SVG |

Para criar um efeito, acrescente uma entrada em `buildEffects()`, em `src/effects.cpp`. O menu e o diálogo são criados automaticamente.

## Licença

[MIT](LICENSE). É um projeto independente: não usa código, ícones nem outros arquivos do paint.net, e não tem vínculo com a dotPDN LLC nem com o Projeto Debian.
