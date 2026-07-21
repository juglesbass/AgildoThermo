#pragma once

class QString;

/// Registo Wayland/KDE: .desktop em ~/.local e icone embutido.
namespace AppBootstrap {

QString resolveThermoIconPath();
void garantirEntradaDesktop();
void configurarIdentidadeApp();

} // namespace AppBootstrap
