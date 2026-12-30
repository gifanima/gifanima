<div align="center">

<img src="assets/icons/hicolor/256x256/apps/gifanima.png" alt="gifanima" width="84" height="84" />

# gifanima

GIFs animados transparentes e *desktop pets* na tela — nativo, leve e open source.

<p>
  <a href="https://github.com/gifanima/gifanima/releases/latest">
    <img src="https://img.shields.io/badge/v2.8.0-e85d9f?style=flat-square&label=release&labelColor=1b1d26" alt="v2.8.0" />
  </a>
  <img src="https://img.shields.io/badge/Linux%20%7C%20Windows-2b2f3d?style=flat-square" alt="Linux e Windows" />
  <img src="https://img.shields.io/badge/10%20idiomas-2b2f3d?style=flat-square" alt="10 idiomas" />
  <a href="https://gifanima.github.io/">
    <img src="https://img.shields.io/badge/site-gifanima.github.io-2b2f3d?style=flat-square" alt="Site oficial" />
  </a>
</p>

[Download](https://github.com/gifanima/gifanima/releases/latest) · [Site](https://gifanima.github.io/) · [Recursos](#recursos) · [Fontes](#fontes-online) · [Compilar](#como-compilar)

</div>

<br />

<table>
  <tr>
    <td><img src="docs/screenshots/home-dark.png" alt="gifanima — Tema escuro" /></td>
    <td><img src="docs/screenshots/home-light.png" alt="gifanima — Tema claro" /></td>
  </tr>
</table>

<p align="center">
  <img src="docs/screenshots/online-dark.png" alt="gifanima — Galeria online" width="88%" />
</p>

## Download

- **Linux (x86_64):** [`gifanima-x86_64.AppImage`](https://github.com/gifanima/gifanima/releases/latest) — 1,58 MB (portátil)
- **Windows (x64):** [`gifanima.exe`](https://github.com/gifanima/gifanima/releases/latest) — 1,57 MB (executável único)

## Recursos

- **Material Design 3** em tema escuro, claro ou seguindo o sistema, com fundo animado suave e pausa automática quando sem foco.
- **Baixo consumo:** daemon Wayland em C puro com *streaming* no Linux (launcher GTK4 fecha e libera memória quando a bandeja está ativa) e executável nativo Win32/GDI+ no Windows.
- **Controle direto na tela:** modo *Sobrepor tudo* ou *Apenas área de trabalho*, compatível com `Win + D` (Windows) e edição de widgets no Hyprland (`Super+Shift+D`).
- **Mini painel no botão direito:** pausar, travar, topo/fundo, espelhar, tamanho, opacidade, velocidade, centralizar, substituir e remover.
- **Modo ocioso:** pausa automaticamente os GIFs quando há uma janela focada ou maximizada.
- **Atualizações e downloads:** ícone discreto no canto superior direito com busca no GitHub e opção de atualização automática, além de botão para salvar GIFs na pasta *Downloads*.
- **10 idiomas** com troca imediata: PT-BR, EN, ES, FR, DE, IT, RU, JA, ZH-CN e KO.

## Fontes online

8 fontes públicas (SFW) com foco em GIFs/APNGs animados chibi transparentes e de anime:

- **Safebooru** — 24 categorias (chibi, anime transparente, Miku, Frieren, Bocchi, Vtuber…) e busca livre com autocomplete
- **Danbooru (SFW)** — 13 categorias animadas e busca livre
- **Chibi Showcase (LofiBot)** — coleção curada em estilo *rounded* e *pixel art*
- **nekos.best**, **OtakuGIFs**, **Kawaii.red**, **PurrBot** e **nekos.life** — reações, dança e animações fofas

## Novidades da v2.8.0

- Corrigido o crash da aba Online no Linux (AppImage) quando `XDG_DATA_DIRS` estava vazio.
- Fundo rosa reimplementado com 3 sprites radiais pré-renderizados em ~33 FPS.
- Logo em alta resolução (`256×256` na sidebar e `512×512` em Sobre).
- Ícone discreto de atualizações no canto superior direito com opção de atualização automática.
- Toolbar Online compacta com categorias em barra horizontal rolável, correção do limite de 2 tags do Danbooru e adição de PurrBot e nekos.life.
- Rodapé ajustado (*Encerrar app* sem corte no modo janela).

## Como compilar

<details>
<summary>Linux / AppImage</summary>

Dependências: `gcc`, `make`, `wayland-client`, `wayland-cursor`, `cairo`, `pangocairo`, `libsystemd`, `libpng`, `zlib`, `giflib`, `gtk4`, `libadwaita-1`, `gtk4-layer-shell-0` *(opcional)*, `libsoup-3.0`, `json-glib-1.0`.

```bash
make -j$(nproc)
APPIMAGETOOL=/caminho/para/appimagetool-x86_64.AppImage bash packaging/build-appimage.sh
```

</details>

<details>
<summary>Windows (cross-compile via llvm-mingw)</summary>

```bash
LLVM_MINGW=/caminho/para/llvm-mingw/bin bash windows/build-windows.sh
```

</details>

## Estrutura

```text
src/            # Launcher GTK4 / libadwaita (Linux)
src/daemon/     # Daemon Wayland puro e bandeja D-Bus (Linux)
windows/        # App nativo Win32 + GDI+ + WinHTTP
assets/         # Logo, ícones SVG, fontes OFL, mascot.gif, style.css
docs/           # Capturas de tela
packaging/      # Empacotamento AppImage
```
