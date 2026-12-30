<div align="center">

<img src="assets/icons/hicolor/256x256/apps/gifanima.png" alt="gifanima logo" width="128" height="128" />

# gifanima

**GIFs animados transparentes e *desktop pets* flutuando na sua tela — leve, nativo e open source.**

Acima de todas as janelas ou apenas na área de trabalho, para **Linux (Wayland)** e **Windows (x64)**.

<p>
  <a href="https://github.com/gifanima/gifanima/releases/latest">
    <img src="https://img.shields.io/badge/release-v2.8.0-ff6ea8?style=for-the-badge&labelColor=181a24" alt="Versão v2.8.0" />
  </a>
  <a href="https://gifanima.github.io/">
    <img src="https://img.shields.io/badge/site-gifanima.github.io-e85d9f?style=for-the-badge&labelColor=181a24" alt="Site Oficial" />
  </a>
  <img src="https://img.shields.io/badge/Linux-Wayland%20%2B%20AppImage-5b9bd5?style=for-the-badge&logo=linux&logoColor=white&labelColor=181a24" alt="Linux AppImage" />
  <img src="https://img.shields.io/badge/Windows-Win32%20%2B%20GDI%2B-00a4ef?style=for-the-badge&logo=windows&logoColor=white&labelColor=181a24" alt="Windows x64" />
  <img src="https://img.shields.io/badge/idiomas-10-ff8cc2?style=for-the-badge&labelColor=181a24" alt="10 idiomas" />
  <img src="https://img.shields.io/badge/fontes%20online-8-c084fc?style=for-the-badge&labelColor=181a24" alt="8 fontes online" />
</p>

<p>
  <a href="https://github.com/gifanima/gifanima/releases/latest"><strong>⬇ Baixar última versão</strong></a>
  &nbsp;•&nbsp;
  <a href="https://gifanima.github.io/"><strong>🌐 Site Oficial</strong></a>
  &nbsp;•&nbsp;
  <a href="#-capturas-de-tela"><strong>🖼️ Capturas</strong></a>
  &nbsp;•&nbsp;
  <a href="#-recursos"><strong>✨ Recursos</strong></a>
  &nbsp;•&nbsp;
  <a href="#-fontes-online"><strong>🔎 Fontes Online</strong></a>
  &nbsp;•&nbsp;
  <a href="#-como-compilar"><strong>🛠️ Compilar</strong></a>
</p>

</div>

---

## 🖼️ Capturas de Tela

<div align="center">

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/screenshots/home-dark.png" alt="gifanima v2.8.0 — Tema Escuro (Material Design 3)" />
      <br />
      <sub><strong>Tema Escuro (Obsidian Sakura)</strong> — Interface Material Design 3 com ícone discreto de atualizações no canto superior direito</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/screenshots/home-light.png" alt="gifanima v2.8.0 — Tema Claro (Sakura Blossom)" />
      <br />
      <sub><strong>Tema Claro (Sakura Blossom)</strong> — Suporte real a Escuro, Seguir sistema e Claro em ambas as plataformas</sub>
    </td>
  </tr>
</table>

<p>
  <img src="docs/screenshots/online-dark.png" alt="gifanima v2.8.0 — Repositório Online com GIFs chibi transparentes" width="92%" />
  <br />
  <sub><strong>Repositório Online</strong> — Barra compacta (Busca + Fonte + Atualizar), categorias em barra horizontal rolável e 8 fontes públicas SFW</sub>
</p>

<p>
  <img src="assets/mascot.gif" alt="Mascote chibi animado transparente do gifanima" width="96" />
  <br />
  <sub><em>Exemplo de animação chibi com fundo transparente suportada diretamente no desktop</em></sub>
</p>

</div>

---

## ✨ Recursos

<table>
  <tr>
    <td width="50%" valign="top">

### 🎨 Visual Material Design 3
- **Sakura Pink Dark & Light** idênticos no Linux (GTK4/libadwaita) e no Windows (GDI+ anti-aliased + DPI `PerMonitorV2`).
- **Fundo animado ultra-suave:** 3 sprites radiais pré-renderizados (`256×256`) em ~33 FPS com pausa automática quando sem foco.
- **Tipografia & ícones próprios:** `Bricolage Grotesque` + `Plus Jakarta Sans` embutidas e logo `256×256` / `512×512` em alta nitidez.

    </td>
    <td width="50%" valign="top">

### ⚡ Leve e Inteligente
- **Linux em dois processos:** daemon residentes em C puro (`gifanima`) com decodificação em *streaming* e launcher GTK4 sob demanda que libera 100% da RAM ao fechar.
- **Windows portátil:** executável único (~1,57 MB, zero DLLs externas) com worker pool limitado.
- **Modo Ocioso:** pausa os GIFs automaticamente quando há uma janela focada ou maximizada (desabilitado enquanto a sobreposição total está ativa).

    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">

### 🪟 Controle Total na Tela
- Modo **Sobrepor tudo** (`LAYER_OVERLAY` / `HWND_TOPMOST`) ou **Apenas área de trabalho** (`LAYER_BOTTOM` / `HWND_BOTTOM`).
- Compatível com **`Win + D`** no Windows e com edição da área de trabalho / widgets no Hyprland (`Super+Shift+D`, via `socket2.sock`).
- **Mini painel no botão direito:** tocar/pausar, travar, topo/fundo, espelhar, tamanho, opacidade, velocidade, centralizar, substituir e remover.

    </td>
    <td width="50%" valign="top">

### 🌍 Pronto para o Dia a Dia
- **10 idiomas com troca em tempo real:** Português (BR), English, Español, Français, Deutsch, Italiano, Русский, 日本語, 中文 (简体) e 한국어.
- **Atualizações diretas do GitHub:** ícone discreto no canto superior direito com versão atual, busca manual e opção de **Atualização automática**.
- **Download local:** salve qualquer GIF direto na pasta **Downloads** pela aba Na Tela, Biblioteca ou Online.
- **Bandeja do sistema e autostart** confiáveis no Linux (`StatusNotifierItem` D-Bus + XDG/systemd) e no Windows (`HKCU\...\Run`).

    </td>
  </tr>
</table>

---

## 🔎 Fontes Online

Explore **8 fontes públicas (SFW)** com foco em GIFs e APNGs animados **chibi transparentes** e de anime:

| Fonte | Destaque | Busca Livre |
| :--- | :--- | :---: |
| **Safebooru** | 24 categorias com foco em *chibi/anime transparente* (Miku, Neko, Frieren, Bocchi, Vtuber, Pixel Chibi…) | ✅ + Autocomplete |
| **Danbooru (SFW)** | 13 categorias animadas filtradas para classificação *general/sensitive* | ✅ (limite 2 tags) |
| **Chibi Showcase (LofiBot)** | Coleção curada de chibis *rounded* e *pixel art* transparentes | — |
| **nekos.best** | Reações, dança, expressões e humor em alta qualidade | — |
| **OtakuGIFs** | Reações rápidas de comédia, ação e celebração | — |
| **Kawaii.red** | GIFs fofos e expressões de anime | — |
| **PurrBot** | Animações SFW fofas (`dance`, `hug`, `pat`, `blush`, `comfy`…) | — |
| **nekos.life** | Clássicos de reações animadas em GIF | — |

---

## 📦 Download & Instalação

| Plataforma | Arquivo | Tamanho | Observação |
| :--- | :--- | :---: | :--- |
| **Linux (x86_64)** | [`gifanima-x86_64.AppImage`](https://github.com/gifanima/gifanima/releases/latest) | **1,58 MB** | Portátil (`chmod +x` e executar) |
| **Windows (x64)** | [`gifanima.exe`](https://github.com/gifanima/gifanima/releases/latest) | **1,57 MB** | Portátil, executável único (zero instalação) |

> **Dica (Linux):** ao ativar *Iniciar com o Linux*, o gifanima cria automaticamente o atalho XDG (`~/.config/autostart/gifanima.desktop`) e a unidade `systemd --user` (`gifanima.service`) para funcionar tanto em GNOME/KDE quanto em Hyprland/Sway/Niri.

---

## 📜 Novidades da v2.8.0

- **Crash da aba Online no Linux (AppImage) corrigido:** resolvido `SIGABRT` em `libgiognomeproxy.so` quando `XDG_DATA_DIRS` estava vazio (`AppRun` + proteção preventiva em `src/main.c` e `src/online.c`).
- **Fundo rosa animado ultra-suave:** 3 sprites radiais pré-renderizados (`256×256`) com delta-time real em ~33 FPS.
- **Logo em alta resolução:** `256×256` nítida na sidebar (`52×52`) e `512×512` em Sobre.
- **Botão discreto de atualizações no canto superior direito:** apenas o símbolo de update com popover/menu e opção de **Atualização automática**.
- **Toolbar Online otimizada + 8 fontes:** busca + fonte + atualizar em uma linha, categorias em barra horizontal rolável, correção do HTTP 422 no Danbooru e adição de **PurrBot** e **nekos.life**.
- **Rodapé corrigido:** texto *Encerrar app* sem corte no modo janela.
- **Auditoria completa e 0 warnings** no build Linux e no cross-compile Windows (`llvm-mingw`), com `174/174` strings alinhadas nos 10 idiomas.

<details>
<summary><strong>Ver novidades anteriores (v2.7.0 / v2.6.0)</strong></summary>

- **v2.7.0:** Material Design 3 Sakura Pink (Escuro & Claro), correção da bandeja D-Bus e autostart no Linux, restack via `socket2.sock` no Hyprland (`Super+Shift+D`), Modo Ocioso, atualizador do GitHub e download direto para Downloads.
- **v2.6.0:** 10 idiomas integrados, botão direto para o GitHub, fontes `Bricolage Grotesque` + `Plus Jakarta Sans` e ícones vetoriais personalizados.

</details>

---

## 🛠️ Arquitetura & Como Compilar

```text
gifanima/
├── src/                  # Launcher GTK4 / libadwaita (Linux)
│   └── daemon/           # Daemon Wayland puro, stream_anim.c e bandeja D-Bus
├── windows/              # App nativo Win32 + GDI+ + WinHTTP (gifanima_win.cpp)
├── assets/               # Logo (32–512px), ícones SVG, fontes OFL, mascot.gif, style.css
├── docs/screenshots/     # Capturas usadas nesta página
├── packaging/            # Script de empacotamento AppImage
└── protocols/            # XMLs xdg-shell e wlr-layer-shell-unstable-v1
```

<details>
<summary><strong>Instruções de compilação (Linux, AppImage e Windows)</strong></summary>

#### Linux
Dependências: `gcc`, `make`, `wayland-client`, `wayland-cursor`, `cairo`, `pangocairo`, `libsystemd`, `libpng`, `zlib`, `giflib`, `gtk4`, `libadwaita-1`, `gtk4-layer-shell-0` *(opcional)*, `libsoup-3.0`, `json-glib-1.0`.

```bash
make -j$(nproc)
APPIMAGETOOL=/caminho/para/appimagetool-x86_64.AppImage bash packaging/build-appimage.sh
```

#### Windows (cross-compile no Linux via `llvm-mingw`)
```bash
LLVM_MINGW=/caminho/para/llvm-mingw/bin bash windows/build-windows.sh
```

</details>

---

<div align="center">

Feito com carinho para deixar sua área de trabalho mais viva 🌸
<br />
<a href="https://gifanima.github.io/">Site Oficial</a> •
<a href="https://github.com/gifanima/gifanima/releases">Releases</a> •
<a href="https://github.com/gifanima/gifanima/issues">Reportar bug / Sugerir recurso</a>

</div>
