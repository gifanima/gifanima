# gifanima v2.5.0

Aplicativo nativo ultra-leve para **Windows** e **Linux** que mantém múltiplos GIFs animados transparentes e desktop pets direto na sua tela — acima de todas as janelas ou apenas na área de trabalho.

Site oficial: https://gifanima.github.io/

## Arquitetura

### Linux (Pure-Wayland + GTK4 sob demanda)
- `src/daemon/` (`gifanima`): daemon residente em C puro com auto-recuperação de superfícies (`closed`/hotplug/healthcheck), modo Overlay/Desktop e bandeja D-Bus.
- Fundo escuro com brilho rosa desfocado animado (orb radial dinâmico) atrás do launcher em ambas as plataformas (Linux GTK4/Cairo e Windows Win32/GDI).
  - Decodificador em streaming (`stream_anim.c`): mantém apenas 1 canvas ativo (~12 MB RSS).
  - Suporta alternar entre modo **Overlay** (`LAYER_OVERLAY`) e **Área de trabalho** (`LAYER_BOTTOM` com restack automático após boot para ficar acima de widgets de desktop).
  - Autostart duplo: `~/.config/autostart/gifanima.desktop` + `~/.config/systemd/user/gifanima.service`.
  - Instalação automática de ícones e `io.github.gifanima.desktop` para dock/taskbar Wayland.
- **`src/` (`gifanima-launcher`)**: interface GTK4 + libadwaita sob demanda (`GSK_RENDERER=cairo`) que encerra completamente ao fechar quando a bandeja está ativa.

### Windows (`windows/gifanima_win.cpp`)
- Executável único portátil (`Win32 + GDI + GDI+ decode + WinHTTP`, zero DLLs externas).
- Thumbnails compactas pré-rasterizadas (`ThumbStrip`), worker pool limitado (3 threads), back-buffer persistente e invalidação parcial de miniaturas.
- `SetWinEventHook` (0% CPU) para suportar **`Win + D`**, modo **Sobrepor tudo** (`HWND_TOPMOST`) e modo **Apenas área de trabalho** (`HWND_BOTTOM`).
- Mini painel customizado dark no botão direito (barra degradê rosa→teal, sliders de tamanho e opacidade, velocidade, espelhar, centralizar, substituir e remover).
- Autostart sincronizado diretamente com `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\gifanima`.

## 6 Fontes Online Integradas
- **Safebooru** (19 categorias + busca livre por personagem com fallback via autocomplete)
- **Danbooru (SFW)**
- **nekos.best**
- **OtakuGIFs**
- **Kawaii.red**
- **Chibi Showcase (LofiBot)**

## Estrutura do Projeto

- `src/` — launcher GTK4/libadwaita (Linux)
- `src/daemon/` — daemon Wayland puro, decoder em streaming e bandeja D-Bus (Linux)
- `protocols/` e `build/proto/` — XMLs e código gerado de `xdg-shell` e `wlr-layer-shell-unstable-v1`
- `assets/` — ícone principal, tamanhos `hicolor` (32–512px), `mascot.gif`, `style.css` e `gifanima.desktop`
- `packaging/build-appimage.sh` — empacotador AppImage (Linux)
- `windows/` — código-fonte completo (`gifanima_win.cpp`), ícone `.ico`, manifesto, recursos `.rc`, mascote e script de build cruzado (`build-windows.sh`)

## Como Compilar

### Linux
Dependências: `gcc`, `make`, `wayland-client`, `wayland-cursor`, `cairo`, `pangocairo`, `libsystemd`, `libpng`, `zlib`, `giflib`, `gtk4`, `libadwaita-1`, `gtk4-layer-shell-0`, `libsoup-3.0`, `json-glib-1.0`.

```bash
make
make appimage
```

### Windows (cross-compile no Linux via llvm-mingw)
```bash
bash windows/build-windows.sh
```
Gera `gifanima.exe` estático (sem DLLs externas).
