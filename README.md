# KTorrentSearch Qt

Buscador nativo de torrents (Qt Widgets, C++20) con motores nova3 y envío
directo a Transmission Qt.

## Instalación (usuario, sin sudo)

Requisitos en CachyOS/Arch:

```bash
sudo pacman -S cmake ninja extra-cmake-modules qt6-base qt6-tools kf6-coreaddons kf6-i18n kf6-kio kf6-kwidgetsaddons python3
```

Compilar, probar e instalar en `~/.local`:

```bash
cmake -S . -B build -GNinja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

Esto instala:

- `~/.local/bin/ktorrentsearch-qt`
- `~/.local/share/ktorrentsearch-qt/nova3/` (motores Python)
- `~/.local/share/applications/org.cesar.ktorrentsearch-qt.desktop`
- `~/.local/share/icons/hicolor/scalable/apps/org.cesar.ktorrentsearch-qt.svg`

La primera vez que se ejecuta, los motores se copian a
`~/.local/share/ktorrentsearch-qt/nova3/` (runtime de usuario), desde donde
la aplicación los ejecuta con `python3`.

## Uso

```bash
~/.local/bin/ktorrentsearch-qt            # o desde el lanzador de aplicaciones
~/.local/bin/ktorrentsearch-qt ubuntu     # búsqueda inicial
ktorrentsearch-qt --help
```

> El `.desktop` generado usa la ruta absoluta del binario, por lo que funciona
> desde el menú aunque `~/.local/bin` no esté en el `PATH` de la sesión gráfica.
> Para ejecutarlo desde una terminal sí conviene añadirlo al `PATH`
> (en zsh ya está en `~/.zshrc`).

### Interfaz

- **Barra lateral** (categorías, filtro por motor, búsquedas recientes):
  se muestra/oculta con el botón **«Barra lateral»** de la barra de
  herramientas o el atajo **Ctrl+B**. Su visibilidad y el ancho del panel
  se recuerdan entre sesiones.
- **Coincidencias exactas** (activado por defecto): solo se muestran
  resultados cuyo título contiene **todas** las palabras de la búsqueda,
  ignorando acentos y puntuación. Si indicas temporada/episodio (`s01e02`,
  `1x02`, «season 1»…), el título debe coincidir cuando lo especifica;
  las películas sin temporada en el título se aceptan (p. ej. al buscar
  `Blade Runner 2049 s01` aparece la película, no packs de otras series).
  Desactiva la casilla para ver todo lo que devuelvan los motores.
- **Historial de búsquedas**: la lista «Búsquedas recientes» tiene botón
  **«Limpiar»** para borrarla y selector **«Máx.»** (0–100, por defecto
  10; 0 = sin historial) que borra automáticamente las entradas más
  antiguas al superarlo. Se aplica solo al buscar, sin procesos en
  segundo plano: la lista vive acotada en memoria y en `QSettings`.
- **Resultados**: doble clic en una fila para enviarla a Transmission Qt.
  El **menú contextual** (clic derecho sobre una fila, como en qBittorrent)
  ofrece descargar en Transmission Qt, abrir la página de descripción y
  copiar (nombre, enlace de descarga o URL de la descripción). Con
  **Ctrl+clic** se seleccionan varias filas y las acciones se aplican a
  todas (las descargas se envían una a una y las copias se unen con saltos
  de línea).
- **Motores de búsqueda**: botón **«Configurar motores de búsqueda…»** de
  la barra de herramientas (atajo **Ctrl+,**). Desde ahí se
  puede **añadir** un plugin `.py`, **habilitar/deshabilitar** motores,
  **eliminar** los que no se quieran, restaurarlos todos o descargar sus
  actualizaciones. Los cambios se preparan en el diálogo y se aplican con
  **Aplicar**/**Aceptar**; **Cancelar** los descarta. La lista «Filtrar por
  motor» de la barra lateral solo filtra los resultados ya obtenidos.

## Desinstalación

```bash
rm -rf ~/.local/share/ktorrentsearch-qt \
       ~/.local/bin/ktorrentsearch-qt \
       ~/.local/share/applications/org.cesar.ktorrentsearch-qt.desktop \
       ~/.local/share/icons/hicolor/scalable/apps/org.cesar.ktorrentsearch-qt.svg
```
