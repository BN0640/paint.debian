# paint.debian

Editor de imagens para Debian com a disposição, as ferramentas e os atalhos do paint.net. Foi escrito do zero em C++ e Qt 6, com interface em inglês.

![Captura de tela](docs/captura.png)

É um projeto independente. Não usa código nem ícones do paint.net, e não tem vínculo com a dotPDN LLC nem com o Projeto Debian. Licença MIT.

## Instalar

```bash
sudo apt install ./dist/paint-debian_1.0.2_amd64.deb
```

Para remover: `sudo apt remove paint-debian`.

## O que tem

- **19 ferramentas:** seleções (retângulo, laço, elipse e varinha), mover pixels e mover seleção, balde, gradiente, pincel, borracha, lápis, conta-gotas, carimbo, recolorir, texto, linha/curva, 29 formas, zoom e mão.
- **Edição ao vivo:** formas, linhas, gradientes, texto, balde e varinha continuam ajustáveis até você clicar em **Finish**. O Ctrl+Z desfaz um ajuste por vez.
- **Camadas** com 14 modos de mesclagem, opacidade, arrastar para reordenar e Rotate / Zoom.
- **13 ajustes e 40 efeitos**, com prévia ao vivo na imagem, limitada à seleção.
- **Janelas flutuantes** Tools, History, Layers e Colors (F5 a F8), que grudam nas bordas e guardam a posição.
- **Várias imagens abertas**, com miniaturas no topo. Abrir um arquivo reaproveita a janela que já está aberta.
- **Temas** claro e escuro, réguas, grade de pixels e unidades em px, in e cm.
- **Formatos:** PNG, JPEG, BMP, GIF, TIFF, WebP, TGA, ICO, AVIF, JPEG XL, HEIC e outros, conforme os plugins do Qt instalados. Para manter as camadas, salve em **OpenRaster (.ora)**, que também abre no GIMP e no Krita.

Os atalhos estão no botão de ajuda (F1).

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
