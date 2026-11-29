# Geometry Dash for Nintendo GameCube

<p align="center">
  A demake / port of <b>Geometry Dash</b> for the Nintendo GameCube.<br>
  Un demake o port de <b>Geometry Dash</b> para la Nintendo GameCube.
</p>

<p align="center">
  <a href="#english">English</a> · <a href="#español">Español</a>
</p>

> **Geometry Dash** and its respective resources are by RobTop Games.<br>
> **Geometry Dash**, recursos y derechos van para RobTop Games.

---

## English

### About
This is a demake / port of **Geometry Dash** for the Nintendo GameCube, forked from the 3DS and PSP ports and using the OptiJuegos PS2 port as a base for the menus and the 2.0 content.

It does not include online levels, the editor, or GD 2.1+ objects and triggers.

### Installation
You need a GameCube with Swiss and 50 MB of free space.

1. Download the zip from [Releases](../../releases/latest).
2. Extract it to the root of your storage card. It contains the `gdgc` folder, which has the whole game inside.<br>
   **If you use the .iso version, put it anywhere you want.**
3. On your GameCube, open the `/gdgc/` folder and start the DOL.

### Custom levels
This only works with the DOL version: the disc (ISO) version can't add files.

1. Get the level as a `.gmd` file, and its song as an `.mp3`.
2. Rename the song to the song's Newgrounds ID number, for example `467339.mp3`.
3. On the SD card, put the level in `gdgc/external_levels/` and the song in `gdgc/saved_songs/`.
4. In the game, open **Creator → Custom** and play!

### Building
#### 1. Install devkitPro
1. Download the [devkitPro](https://devkitpro.org/wiki/Getting_Started) installer and run it.
2. Launch **devkitPro → MSYS2**.
3. In that terminal, type this and continue:

   ```sh
   pacman -S --needed gamecube-dev ppc-mpg123 ppc-zlib
   ```

#### 2. Install Python and Pillow
Python runs the script that converts the game's art into the GameCube's format. Pillow is the image library it uses.

1. Download [Python](https://www.python.org/downloads/) and run the installer.
2. Remember to check **Add python.exe to PATH**.
3. Open a normal terminal window and run:

   ```sh
   python -m pip install Pillow
   ```

#### 3. Compile the game
1. In the devkitPro window, go to the folder where the source is. For example:

   ```sh
   cd "/c/Users/YourName/Desktop/Geometry Dash GameCube"
   ```

2. Choose what you want to build:

   | File | Build with | Result |
   | --- | --- | --- |
   | ISO | `make disc` | `out/GeometryDashGC.iso` |
   | DOL | `make` | `out/GeometryDashGC.dol` and the `out/gdgc` folder |

The first build takes a few minutes. Building again later is faster. Everything you compile appears inside a folder called `out`.

### Troubleshooting
| Error | How to fix it |
| --- | --- |
| `make: command not found` | You are in the wrong terminal. Open **devkitPro → MSYS2**, not any other terminal or cmd. |
| `Python 3 with Pillow was not found` | Either Python is missing, or Pillow isn't installed. Follow **2. Install Python and Pillow** again, run `python -m pip install Pillow`, and build again. |

### Credits
- **camila314**: Pathfinder mod's physics
- **AleFunky**: creator of the 3DS port
- **rLeo2023**: creator of the PSP port
- **OptiJuegos**: creator of the PS2 port, the 2.0 assets and some menus

#### Licenses
- This unofficial GameCube port is a fork of rLeo2023's Geometry Dash PSP, which is based on AleFunky and contributors' GD3DS. The GameCube changes include GX rendering, controller support, disc and SD loading, 4:3 menus, and the 2.0 objects and robots (art from the OptiJuegos PS2 pack and GD itself).
  [PSP upstream](https://github.com/rLeo2023/geometrydash-psp)
  · [3DS upstream](https://github.com/AleFunky/gd3ds)
- GD3DS licenses its own code and original assets under Creative Commons Attribution-ShareAlike 4.0 (CC BY-SA 4.0). When sharing adaptations of that material, credit the upstream authors, identify changes, and apply CC BY-SA 4.0 to the adapted material. The PSP repository does not list a separate license for PSP-specific additions. Confirm reuse terms with the PSP author before redistributing those additions.
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)
- The Geometry Dash game, its assets and music remain subject to the rights of RobTop Games and the respective rights holders. Verify permission before sharing asset files or builds containing them.
- Bundled libraries: cJSON uses the MIT license (`vendor/cjson/LICENSE`). The color library by Jake Besworth uses the Apache License 2.0 (see `libraries/color.c` and `libraries/color.h`).
  [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)
- The GameCube executable also links libogc, libfat, mpg123 and zlib. Keep the license notices from your installed packages with any redistribution, as their terms require.

---

## Español

### Qué es
Este es un demake / port de **Geometry Dash** para la Nintendo GameCube, basado en los ports de 3DS y PSP, y que usa el port de PS2 de OptiJuegos como base para los menús y el contenido de la 2.0.

No incluye niveles online, el editor, ni objetos o triggers de GD 2.1 en adelante.

### Instalación
Necesitas una GameCube con Swiss y 50 MB de espacio libre.

1. Descarga el zip desde [Releases](../../releases/latest).
2. Extráelo en la raíz de tu tarjeta de memoria. Contiene la carpeta `gdgc`, que tiene todo el juego adentro.<br>
   **Si usas la versión .iso, ponla donde quieras.**
3. En tu GameCube, abre la carpeta `/gdgc/` e inicia el DOL.

### Niveles custom
Esto solo funciona con la versión DOL, ya que a la versión de disco (ISO) no se le pueden agregar archivos.

1. Consigue el nivel como `.gmd`, y su canción como `.mp3`.
2. Renombra la canción con su número de ID de Newgrounds, algo como `467339.mp3`.
3. En la tarjeta SD, pon el nivel en `gdgc/external_levels/` y la canción en `gdgc/saved_songs/`.
4. En el juego, abre **Creator → Custom** ¡y a jugar!

### Compilar
#### 1. Instala devkitPro
1. Descarga el instalador de [devkitPro](https://devkitpro.org/wiki/Getting_Started) y ejecútalo.
2. Abre **devkitPro → MSYS2**.
3. En esa terminal, escribe esto y continúa:

   ```sh
   pacman -S --needed gamecube-dev ppc-mpg123 ppc-zlib
   ```

#### 2. Instala Python y Pillow
Python ejecuta el script que convierte los gráficos del juego al formato de la GameCube. Pillow es la librería de imágenes que usa.

1. Descarga [Python](https://www.python.org/downloads/) y ejecuta el instalador.
2. Acuérdate de marcar **Add python.exe to PATH**.
3. Abre una terminal normal y ejecuta:

   ```sh
   python -m pip install Pillow
   ```

#### 3. Compila el juego
1. En la ventana de devkitPro, ve a la carpeta donde está el código. Por ejemplo:

   ```sh
   cd "/c/Users/TuNombre/Desktop/Geometry Dash GameCube"
   ```

2. Elige qué quieres compilar:

   | Archivo | Compilar con | Resultado |
   | --- | --- | --- |
   | ISO | `make disc` | `out/GeometryDashGC.iso` |
   | DOL | `make` | `out/GeometryDashGC.dol` y la carpeta `out/gdgc` |

La primera compilación tarda unos minutos. Las siguientes son más rápidas. Todo lo que compiles aparece dentro de una carpeta llamada `out`.

### Si algo falla
| Error | Cómo arreglarlo |
| --- | --- |
| `make: command not found` | Estás en la terminal equivocada. Abre **devkitPro → MSYS2**, no otra terminal ni cmd. |
| `Python 3 with Pillow was not found` | Falta Python, o Pillow no está instalado. Vuelve a seguir **2. Instala Python y Pillow**, ejecuta `python -m pip install Pillow` y compila de nuevo. |
