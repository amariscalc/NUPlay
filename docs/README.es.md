<p align="center"><img src="images/aurora.svg" width="100%" alt="NUPlay Aurora"></p>

<p align="center">
  <strong>Nintendo Switch 2 homebrew</strong> &nbsp; · &nbsp; <a href="../VERSION">v0.6.0</a> &nbsp; · &nbsp; <a href="https://github.com/amariscalc">@amariscalc</a> &nbsp; · &nbsp; <a href="https://github.com/RikyXerez">@Riky_Xerez</a><br>
  <a href="../README.md">English</a> &nbsp; · &nbsp; <a href="#primeros-pasos">Primeros pasos</a> &nbsp; · &nbsp; <a href="#emuladores">Emuladores</a> &nbsp; · &nbsp; <a href="#controles">Controles</a> &nbsp; · &nbsp; <a href="#compilar">Compilar</a> &nbsp; · &nbsp; <a href="#transferencias">Transferencias</a>
</p>

**NUPlay Aurora** organiza tu colección en una estantería. Pasa de Game Boy a Dreamcast con los botones superiores, toca una portada para seleccionarla o abre un archivo de Switch 2 para explorar su contenido, ver vídeos y comprobar su integridad.

## Primeros pasos

1. [Compila Aurora](#compilar) o utiliza un paquete para la SD de confianza. Haz una copia de la tarjeta y las partidas antes de actualizar.
2. Extrae **`NUPlay-Aurora-0.6.0-SD.zip`** en la raíz de la microSD. Combina la carpeta `switch/` y conserva los directorios ocultos. Debe quedar `/switch/NUPlay/NUPlay.nro`.
3. Abre Aurora desde **hbmenu** en un entorno homebrew compatible con Switch 2. Al iniciar por primera vez se crean las carpetas de cada sistema.
4. Añade tus juegos y portadas. En **Emuladores**, selecciona el sistema con <kbd>L</kbd> / <kbd>R</kbd> y pulsa <kbd>Y</kbd> para actualizar.

### Tu primera portada

```text
switch/GAMES/emulators/GBA/
├── Starlight.gba
└── covers/
    └── Starlight.png
```

Usa el mismo nombre para el juego y la portada. Aurora busca primero en `covers/`, después junto al juego y por último en la carpeta propia del juego como `cover.png` o `cover.jpg`. Las dos colecciones de Switch comparten `/switch/GAMES/covers/`.

También puedes descargarla desde la consola: en un juego de **Emuladores**, <kbd>X</kbd> y **Descargar portada** (o <kbd>−</kbd> sobre el archivo en el explorador). NUPlay la busca por el nombre del juego en [libretro-thumbnails](https://github.com/libretro-thumbnails/libretro-thumbnails) y te la enseña antes de guardarla en `covers/`. Necesita conexión a Internet. En un juego de **Switch 2** la opción es la misma: busca su icono en [nlib](https://github.com/ghost-land/nlib-api) por el número del juego, que lee del NUP.

Para usar una imagen tuya, elige **Añadir carátula desde la SD** en el mismo menú y busca un PNG o JPG. NUPlay guarda una copia cuadrada en `/switch/NUPlay/covers/`, que va por delante de las demás, y no toca tu imagen. **Restaurar portada original** la quita. En los juegos de Switch con carátula propia, también aparta la que haya en `covers/` (queda como `.old`).

## Emuladores

Las carpetas de la tabla van dentro de **`/switch/GAMES/emulators/`**. Aurora explora cada carpeta y un nivel de subcarpetas. Las extensiones son ejemplos que reconoce el catálogo. La compatibilidad depende de cada título.

| Sistema | Carpeta | Núcleo | Formatos | Ejecución |
| --- | --- | --- | --- | --- |
| Game Boy | `GB` | Gambatte | GB, DMG | Aurora |
| Game Boy Color | `GBC` | Gambatte | GBC, GB | Aurora |
| Game Boy Advance | `GBA` | gpSP | GBA | Aurora |
| NES | `NES` | FCEUmm | NES, FDS, UNIF | Aurora |
| Super Nintendo | `SNES` | Snes9x 2010 | SFC, SMC | Aurora |
| Mega Drive / Genesis | `MD` | Genesis Plus GX | MD, GEN, SMD | Aurora |
| Sega Saturn | `SATURN` | Yabause | CUE, CHD, M3U | Aurora |
| PlayStation | `PSX` | PCSX-ReARMed | CUE, CHD, PBP, M3U | PSX NRO |
| PlayStation 2 | `PS2` | OunceSX2 / SW2PS2 | ISO, CHD, CSO | PS2 NRO |
| PSP | `PSP` | PPSSPP | ISO, CSO, PBP | PSP NRO |
| Dreamcast | `DC` | Flycast | GDI, CDI, CHD | RetroArch |
| Nintendo 3DS | `3DS` | Toronja | 3DS, CCI, CXI, 3DSX | 3DS NRO |

**Nintendo 3DS** · Usa copias tuyas ya descifradas: Aurora marca cada juego como cifrado o descifrado y no abre los cifrados. La pantalla superior sale en grande y la inferior al lado. Pulsa el <kbd>stick derecho</kbd> para intercambiarlas y mantenlo pulsado para cambiar de distribución. La inferior se toca con el dedo o, al pulsar el <kbd>stick izquierdo</kbd>, con un puntero que se mueve con el stick derecho. <kbd>+</kbd> y <kbd>-</kbd> juntos abren el menú, y al salir del juego se vuelve a Aurora. Las partidas guardadas y los ajustes están en `/switch/toronja/`. Las memorias USB están desactivadas en este emulador: dejaban la consola con la pantalla en negro después de cerrarlo con HOME.

> [!TIP]
> Guarda las pistas junto a su archivo CUE. Aurora puede agrupar `Orbit (Disc 1).chd` y `Orbit (Disc 2).chd` en una lista `Orbit.m3u` en la tarjeta. Usa `covers/Orbit.png` para el conjunto.

<details>
<summary>Herramientas de portadas y sistemas adicionales</summary>

Con la tarjeta montada en el ordenador, ejecuta el [asistente de portadas](../AuroraExtras/catalog.py) desde la raíz del repositorio. Ajusta la ruta de montaje. El asistente omite las portadas existentes y solicita tu clave personal de SteamGridDB cuando la necesita.

```bash
python3 AuroraExtras/catalog.py /mnt/e/switch/GAMES
```

Aurora admite hasta dos sistemas adicionales. Copia `/switch/NUPlay/plugins/example.ini.disabled` a un archivo nuevo con extensión `.ini`, activa `enabled = true` y adapta los [campos del ejemplo](../AuroraExtras/plugins/example.ini). Elige una etiqueta única de 2 a 6 mayúsculas o dígitos y un NRO de confianza que acepte la ruta del juego como argumento. Reinicia Aurora para actualizar la lista.

</details>

## Controles

Utiliza la cruceta, cualquiera de los dos sticks o la pantalla táctil para moverte por la barra lateral, las pestañas y cada pantalla. A la izquierda del todo se vuelve a la barra lateral. La barra inferior muestra las acciones disponibles. El modo ratón de Joy-Con 2 es experimental.

| Pantalla | Controles |
| --- | --- |
| Inicio | Los últimos juegos y tus favoritos, de todas las consolas · <kbd>A</kbd> Jugar · <kbd>X</kbd> Opciones |
| Cualquier juego | <kbd>X</kbd> Opciones: jugar, añadir a favoritos o borrarlo de la tarjeta (las partidas se conservan) |
| Biblioteca | <kbd>A</kbd> Abrir o jugar · <kbd>Y</kbd> Actualizar · <kbd>B</kbd> Inicio · <kbd>+</kbd> Salir de Aurora |
| Emuladores | <kbd>L</kbd> / <kbd>R</kbd>, o arriba hasta la fila de sistemas, Cambiar de sistema · <kbd>A</kbd> Jugar |
| Núcleos integrados y PSX | Pulsa ambos sticks a la vez o toca la pantalla para guardar y cargar estados, ajustar la imagen o elegir **Back to NUPlay** |
| Ficha de Switch 2 | <kbd>L</kbd> / <kbd>R</kbd> Cambiar de pestaña · <kbd>R3</kbd> Ajustes del juego · <kbd>X</kbd> Verificar SHA-256 en **Integridad** |
| Ajustes | Arriba / abajo y <kbd>A</kbd> Idioma (español, inglés o japonés; se pregunta la primera vez que se abre NUPlay), portadas o lista, animaciones (también la intro, que se salta con cualquier botón), renderizador e [icono de NUPlay en el menú HOME](../home-icon/README.md) · <kbd>X</kbd> Animaciones · <kbd>Y</kbd> Renderizador al reiniciar |

## Multimedia

Las apps de YouTube, vídeo, música y radio que haya en la tarjeta, cada una con su icono. <kbd>A</kbd> abre la elegida, y al salir de ella se vuelve a hbmenu. Aurora no las incluye: selecciona una aplicación sin instalar y pulsa <kbd>A</kbd> para descargar su última publicación estable compatible del repositorio oficial, previa confirmación.

- Reconoce [OunceTube](https://github.com/nyathea/ouncetube) y [KaiTube](https://github.com/Sank-kab/KaiTube) (YouTube), [KaiVideo](https://github.com/mizuiroame/kaivideo), [KaiPlayer](https://github.com/mizuiroame/kaiplayer) y [KaiRadio](https://github.com/mizuiroame/kairadio) en `/switch/` o en su propia carpeta dentro de ella.
- También aparece cualquier otro NRO de Switch 2 que copies en `/switch/NUPlay/multimedia/`.
- Para cambiar un icono, pon en esa carpeta un PNG o JPG con el nombre del NRO, como `ouncetube.png`.
- Al iniciar NUPlay se comprueban los cinco repositorios oficiales en segundo plano. Si hay una versión instalada más antigua, el aviso muestra ambas versiones y el tamaño de descarga. <kbd>X</kbd> marca o desmarca cada aplicación, <kbd>A</kbd> instala las seleccionadas en orden y <kbd>B</kbd> pospone la operación: nunca se instala sin autorización.
- En Multimedia, <kbd>X</kbd> comprueba y gestiona la aplicación oficial seleccionada y <kbd>Y</kbd> vuelve a escanear la biblioteca y consulta las cinco. Los NRO personalizados siguen pudiendo abrirse, pero no se actualizan automáticamente. Una versión instalada desconocida solo se sustituye con confirmación expresa; no se vuelve a una versión inferior.
- Si la publicación ofrece un NRO, se instala directamente. Si ofrece un ZIP, se descarga temporalmente y se extrae únicamente el ejecutable reconocido y sus recursos necesarios. OunceTube requiere `ouncetube.nro` y `libcobalt.img`. Tras la operación se eliminan el ZIP y los temporales.
- La confirmación muestra las versiones, el tamaño, el espacio libre y la comprobación de integridad disponible. Durante la descarga se muestran bytes recibidos, porcentaje, velocidad, tiempo transcurrido y estimado restante, además de las fases de verificación, extracción e instalación. La descarga y extracción se pueden cancelar; la sustitución final no se interrumpe.
- Se exige HTTPS y una URL de publicación oficial. Se comprueba SHA-256 si GitHub facilita el digest o existe un manifiesto SHA256SUMS; en otro caso se valida el tamaño y el NRO (y el CRC de las entradas ZIP). Se preparan los ficheros antes de sustituir la versión anterior; las transacciones interrumpidas se recuperan en el siguiente escaneo. No se borran configuraciones de aplicaciones. Detén FTP/USB antes de instalar. Los errores se registran en `/switch/NUPlay/multimedia.log`.
- No se instalan publicaciones sin un recurso compatible e inequívoco. Los ZIP admitidos usan almacenamiento o deflate; no se admiten ZIP64, cifrado ni diseños desconocidos de archivos auxiliares. Las aplicaciones siguen siendo NRO externos y al cerrarlas se vuelve a hbmenu.

Pruebas del gestor sin conexión (Linux/WSL, compilador C y cabeceras de desarrollo de zlib): `python3 tests/test_multimedia.py`.


## Rutas personalizadas y explorador de archivos

<kbd>ZL</kbd> en Switch 2, en Switch 1 o en un emulador abre un explorador en la raíz de la tarjeta, para elegir la carpeta de los juegos de ese sistema. La primera fila de la raíz permite usar la propia raíz de la tarjeta; con un emulador, solo se listan los juegos sueltos en ella, no los de sus carpetas.

- <kbd>A</kbd> abre una carpeta, <kbd>B</kbd> sube, <kbd>X</kbd> usa la carpeta marcada y <kbd>Y</kbd> vuelve a la original. La carpeta elegida sustituye a la de siempre y no se mueve ningún juego. Las partidas, los estados y las BIOS siguen en `/switch/GAMES/emulators/`.
- <kbd>-</kbd> abre las opciones: nueva carpeta, copiar, cortar, pegar y eliminar. Eliminar y sobrescribir piden confirmación, y una copia se puede cancelar. No hay papelera.
- Las carpetas del sistema y de kaiHEN, y las que necesita Aurora, no se pueden eliminar ni cambiar desde ahí. La consola no muestra los nombres con acentos.

## Transferencias

> [!WARNING]
> El servidor FTP da acceso a toda la SD, acepta cualquier credencial y transmite sin cifrar: quien esté en la misma red puede leer, cambiar y borrar archivos. Sigue activo en el resto de Aurora hasta que lo detienes, abres un juego o sales. Usa una red de confianza y detenlo al terminar.

- **USB / MTP** — Conecta un cable USB de datos al puerto USB-C inferior de la consola (ni el superior ni el dock), pulsa <kbd>X</kbd> para elegir MTP y <kbd>A</kbd> para iniciarlo. La SD aparece en el ordenador como "Nintendo Switch 2". El USB sigue activo mientras usas el resto de Aurora y se detiene al salir o al abrir un juego en otro NRO. Mientras copia se ven el nombre del archivo, una barra de progreso, la velocidad y el tiempo que falta, y el porcentaje en la barra lateral de las demás pantallas. <kbd>Y</kbd> cancela la copia, borra el archivo a medias y reinicia la conexión. Espera a que termine la escritura antes de desconectar. Un archivo que no cabe se rechaza antes de copiarlo, y la pantalla dice cuánto espacio liberar.
- **Wi-Fi / FTP** — En **Transferir**, pulsa <kbd>A</kbd> para iniciarlo o detenerlo. Usa el modo pasivo y la dirección que aparece en pantalla. Se ve la SD entera, también las carpetas ocultas, y se pueden copiar archivos en los dos sentidos, crear carpetas, renombrar y borrar. Los juegos `.nup` van en `/switch/GAMES/`. Funciona por el puerto `21`, el habitual de FTP, o por el `1337` o el `5000` si el 21 no está disponible. Un `.nup` que no cabe se rechaza nada más empezar; con los demás archivos, la pantalla avisa cuando la tarjeta está casi llena.

## Compilar

Utiliza **Linux o WSL2** con Bash, Git, Python 3, Docker y `sha256sum`. La compilación requiere conexión a Internet y una imagen Docker local con la etiqueta `ounce-devkit`. En WSL2, trabaja dentro de tu carpeta personal de Linux para agilizar el acceso a los archivos.

<details>
<summary>¿Primera compilación? Prepara la imagen Docker</summary>

Crea una vez la imagen del [entorno de desarrollo](https://github.com/ouncebrew/ounce-devkit) fuera del repositorio de NUPlay.

```bash
git clone --depth 1 https://github.com/ouncebrew/ounce-devkit.git
docker build -t ounce-devkit ./ounce-devkit
```

La compilación requiere devkitA64, libounce, portlibs de Switch 2 y bibliotecas estáticas de FFmpeg. El [identificador registrado](build/toolchain.txt) corresponde al entorno del autor. Una imagen nueva puede diferir.

</details>

```bash
git clone --depth 1 --branch main https://github.com/amariscalc/NUPlay.git
cd NUPlay
docker image inspect ounce-devkit --format '{{.Id}}'
python3 tests/test_package_sd.py && JOBS=6 bash switch2.sh
```

Las ocho [pruebas locales](../tests/test_package_sd.py) usan archivos sintéticos. Después, [switch2.sh](../switch2.sh) compila los núcleos, Aurora, PSP, PS2, RetroArch con Flycast y Toronja. Genera los dos ZIP y comprueba sus sumas SHA-256. Cada ejecución guarda sus registros en `build/run-*/`.

### Contenido de dist/

| Archivo | Contenido |
| --- | --- |
| **`NUPlay-Aurora-0.6.0-SD.zip`** | Estructura para la tarjeta con diez NRO, recursos de RetroArch, avisos y un ejemplo de plugin |
| `NUPlay-Aurora-0.6.0-components.zip` | Siete ejecutables compilados para desarrolladores |
| `SHA256SUMS` | Sumas de comprobación de ambos ZIP |
| `validation.json` | Recuento de archivos y recursos, y hashes de cada ejecutable |

**Loaders de Switch 1 y Switch 2** · El [empaquetador de la SD](../scripts/package-sd.py) copia tres archivos precompilados del repositorio. La compilación no los vuelve a generar.

| Colección | Origen | NRO |
| --- | --- | --- |
| Switch 1 | [sw1](../third_party/sw1/) | `nuplay-switch1.nro` |
| Switch 2 | [sw2](../third_party/sw2/) | `nx2-game.nro`, `nx2-nup-loader.nro` |

<details>
<summary>Volver a empaquetar sin recompilar</summary>

Conserva el ZIP de componentes y `SHA256SUMS` en `dist/`. El empaquetador descarga y guarda en caché el [archivo de RetroArch especificado](build/external-dependencies.json) para obtener los recursos, la base de datos y la información de los núcleos. Si ya tienes ese ZIP, indica su ruta en `RETROARCH_ZIP`.

```bash
python3 scripts/package-sd.py && (cd dist && sha256sum -c SHA256SUMS)
```

</details>

## Ayuda y créditos

**¿Biblioteca vacía?** Revisa la carpeta y la extensión y pulsa <kbd>Y</kbd>. Si aparece **No instalado**, comprueba que extrajiste el ZIP completo de la SD. Si falla la compilación, [abre una incidencia](https://github.com/amariscalc/NUPlay/issues) con el commit, el ID de la imagen Docker, la fase y el primer error relevante. Elimina los datos personales de los registros.

Gracias a los equipos de los emuladores y a quienes contribuyen a libounce, ounce-devkit, Libretro, RetroArch, ounce-mtp, NX2 Flow y NX2 Relink. Consulta las [revisiones de las fuentes](build/emulator-sources.tsv) y los [parches locales](../patches/).

| App | Para | Creada por |
| --- | --- | --- |
| [OunceTube](https://github.com/nyathea/ouncetube) | YouTube | nyathea · Cobalt (Google) · TizenTube, reisxd |
| [KaiTube](https://github.com/Sank-kab/KaiTube) | YouTube | Sank-kab · Switch-NewPipe, mirusu400 |
| [KaiVideo](https://github.com/mizuiroame/kaivideo) | Vídeo | Mizuiro |
| [KaiPlayer](https://github.com/mizuiroame/kaiplayer) | Música | Mizuiro |
| [KaiRadio](https://github.com/mizuiroame/kairadio) | Radio | Mizuiro |

Estas apps son obra de sus autores y no vienen incluidas en Aurora.

**Icono en el menú HOME** · hecho con [SeedSwap](https://github.com/Hinoaaaaaf212/SeedSwap) de Hinoaaaaaf212, SW2 NRO Forwarder de ImDella y nxflow_home de viejunerd (GPL-2.0), y ounce-hbloader (ISC). El código modificado está en [home-icon](../home-icon/README.md).

**Nintendo 3DS** · [Toronja](https://github.com/Olmectron/toronja) de Olmectron, basado en [Dekopon](https://github.com/PalindromicBreadLoaf/dekopon) de PalindromicBreadLoaf y [Azahar](https://github.com/azahar-emu/azahar).

[The Unlicense](../LICENSE) cubre las aportaciones originales de NUPlay. Se mantienen las [licencias de terceros](../THIRD_PARTY_LICENSES.md). La [revisión de redistribución de binarios](build/validation-status.md) sigue pendiente. Las pruebas de empaquetado no acreditan compatibilidad en consola ni permisos de distribución.

Proyecto homebrew independiente de [@amariscalc](https://github.com/amariscalc) y [@Riky_Xerez](https://github.com/RikyXerez). Utiliza solo contenido autorizado. No se incluyen juegos, firmware propietario, BIOS ni claves.
