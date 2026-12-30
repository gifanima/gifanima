# gifanima v2.8.0

Aplicativo nativo ultra-leve para **Windows** e **Linux** que mantém múltiplos GIFs animados transparentes e desktop pets direto na sua tela — acima de todas as janelas ou apenas na área de trabalho.

Site oficial: https://gifanima.github.io/

## Novidades da v2.8.0
- **Correção crítica no Linux (aba Online):** resolvido crash (`SIGABRT` em `libgiognomeproxy.so`) ao abrir a galeria online no AppImage quando `XDG_DATA_DIRS` estava vazio (`AppRun` corrigido + proteção preventiva em `src/main.c` e `src/online.c`).
- **Fundo rosa animado ultra-suave:** reimplementado com 3 sprites radiais pré-renderizados (`256×256`, zero `exp()` por frame) e delta-time real em ~33 FPS (pausado quando sem foco/oculto).
- **Logo em alta resolução:** sidebar passa a usar PNG `256×256` nítido (Linux HiDPI `52×52` e Windows GDI+ `InterpolationModeHighQualityBicubic`) e Sobre usa `512×512`.
- **Botão de atualizações discreto no canto superior direito:** ícone minimalista sempre acessível com popover/menu de versão, verificação manual e toggle de **Atualização automática** (sincronizado com Configurações).
- **Toolbar Online otimizada + 8 fontes públicas:** barra unificada (Busca + Fonte + Atualizar), categorias em barra horizontal rolável, correção do limite de 2 tags do Danbooru e adição de **PurrBot**, **nekos.life** e novos presets chibi transparentes.
- **Rodapé corrigido:** texto "Encerrar app" com folga inferior sem corte no modo janela.
- **Auditoria e 0 warnings:** variáveis `volatile` em `setjmp` (libpng), checagem segura de tipos JSON, envio do valor final do slider no release e remoção de código morto no Windows.

## Novidades da v2.7.0
- **Material Design 3 (Sakura Pink) em ambas as plataformas:** interface unificada (Linux GTK4/libadwaita e Windows GDI+ anti-aliased com superfícies translúcidas, cantos arredondados suaves, sombras sutis, botões em pílula com gradiente e escala DPI `PerMonitorV2`).
- **Tema Claro / Sistema / Escuro corrigido** em ambas as builds (incluindo fundo animado Sakura Blossom no modo claro e mini painel de botão direito adaptado ao tema).
- **Animações aprimoradas:** transições suaves entre abas, animação de entrada no mini painel de botão direito e switches Material 3 animados (0% CPU quando ocioso).
- **Correções Linux (Bandeja, Autostart e Ryoku Shell):**
  - Reconexão automática do ícone na bandeja D-Bus (`NameOwnerChanged` + retry periódico para `StatusNotifierWatcher`).
  - Correção do autostart para apontar ao daemon `gifanima` em vez de `gifanima-launcher`.
  - Listener de eventos `socket2.sock` no Hyprland para reempilhar overlays em modo Desktop após abrir/fechar edição da área de trabalho (`Super+Shift+D`) ou widgets.
- **Modo Ocioso:** pausa automaticamente os GIFs quando há uma janela focada ou maximizada (automaticamente desabilitado quando a sobreposição em todas as janelas está ativa).
- **Atualizações diretas do GitHub:** botão discreto para procurar e baixar a versão mais recente das Releases.
- **Download de GIF para o computador:** botão discreto em Na Tela, Biblioteca e Online para salvar direto na pasta Downloads.

## Novidades da v2.6.0
- **10 idiomas integrados** (Português BR, English, Español, Français, Deutsch, Italiano, Русский, 日本語, 中文 简体, 한국어) com troca em tempo real nas Configurações (launcher, menu de contexto e bandeja).
- **Botão direto para o GitHub** na barra lateral e na tela Sobre (Windows e Linux).
- **Tipografia e ícones renovados:** fontes OFL embutidas (`Bricolage Grotesque` + `Plus Jakarta Sans`) e novos ícones vetoriais personalizados.
- **Mais estabilidade e menor consumo:** buffer do orbe reduzido (64×40), reutilização de `HDC` de scratch e sessão `WinHTTP` no Windows, parser JSON resistente a chaves `}`, throttle de IPC em sliders, fix de `WM_CAPTURECHANGED`, fix de drag relativo no Wayland sem Hyprland, fix de retry infinito de miniaturas com falha, sanitização de campos IPC e proteção contra `NULL` em requisições HTTP.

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

## 8 Fontes Online Integradas
- **Safebooru** (24 categorias com foco em chibi/anime transparente + busca livre com autocomplete)
- **Danbooru (SFW)** (13 categorias + busca livre dentro do limite de tags da API)
- **nekos.best**
- **Chibi Showcase (LofiBot)**
- **OtakuGIFs**
- **Kawaii.red**
- **PurrBot**
- **nekos.life**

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
