# Agildo Thermo (C++)

Monitor na **bandeja do sistema** para KDE Plasma / CachyOS: CPU, GPU, RAM, disco e rede.

Versão nativa em **C++ / Qt6 Widgets** (sem Python), alinhada ao ecossistema [AgildoDock](https://github.com/juglesbass/AgildoDockCpp_Wayland).

## Funcionalidades (v1.0.0)

- Ícones na bandeja com valor desenhado (estilo Thermo Python)
- Leitura via sysfs e `/proc` (k10temp, amdgpu, nvidia-smi opcional)
- Tooltip da CPU com percentagem de uso
- Alertas de temperatura/RAM
- Preferências: visibilidade, cores, intervalo, limites, partição de disco
- Menu: Agildo Specs, Dock, Cheats

## Instalar no sistema (substituir o Thermo Python)

```bash
cd ~/AgildoThermoCpp
chmod +x packaging/instalar-local.sh packaging/gerar-icones.sh
./packaging/instalar-local.sh
```

O script:

1. Gera ícones PNG a partir do SVG (termómetro)
2. Compila e instala em `/usr/bin/agildothermo`
3. Instala `.desktop` e ícones em `/usr/share/icons/hicolor`
4. Remove o pacote/script Python antigo, se existir

Depois:

```bash
agildothermo
```

### Arranque automático (Plasma)

O `instalar-local.sh` activa o autostart automaticamente.

Manualmente:

```bash
./packaging/habilitar-autostart.sh    # activar
./packaging/desabilitar-autostart.sh  # desactivar
```

Reinicia a sessão ou o Plasma após activar.

### Dependências de compilação

```bash
sudo pacman -S qt6-base cmake ninja librsvg
```

### Apenas compilar (sem instalar)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/agildothermo
```

## AUR

`packaging/aur/PKGBUILD` — pacote **`agildothermo`** em C++ (substitui a versão Python no mesmo nome).

```bash
cd packaging/aur
updpkgsums   # após publicar tag v1.0.0 no GitHub
makepkg -si
```

## Ícone

- SVG: `data/icons/hicolor/scalable/apps/org.agildosoft.agildothermo.svg`
- Nome no tema: `org.agildosoft.agildothermo` (alias legado: `agildothermo`)
