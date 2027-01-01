<p align="center"><img src="images/aurora.svg" width="100%" alt="NUPlay Aurora"></p>

<p align="center">
  <strong>Nintendo Switch 2 homebrew</strong> &nbsp; · &nbsp; <a href="../VERSION">v0.6.0</a> &nbsp; · &nbsp; <a href="https://github.com/amariscalc">@amariscalc</a> &nbsp; · &nbsp; <a href="https://github.com/RikyXerez">@Riky_Xerez</a><br>
  <a href="../README.md">English</a> &nbsp; · &nbsp; <a href="MULTIMEDIA.ja.md">マルチメディア（日本語）</a> &nbsp; · &nbsp; <a href="#primeros-pasos">Primeros pasos</a> &nbsp; · &nbsp; <a href="#emuladores">Emuladores</a> &nbsp; · &nbsp; <a href="#controles">Controles</a> &nbsp; · &nbsp; <a href="#multimedia">Multimedia</a> &nbsp; · &nbsp; <a href="#compilar">Compilar</a> &nbsp; · &nbsp; <a href="#transferencias">Transferencias</a>
</p>

**NUPlay Aurora** organiza tu colección en una estantería. Pasa de Game Boy a Dreamcast con los botones superiores, toca una portada para seleccionarla o abre un archivo de Switch 2 para explorar su contenido, ver vídeos y comprobar su integridad.

## Estado de esta rama: Juego en la nube y Multimedia

> [!IMPORTANT]
> La rama `feature/cloud-gaming` conserva todas las funcionalidades de **NUPlay Aurora 0.6.0** e incorpora el gestor de Multimedia y una nueva sección Juego en la nube, basada en los clientes homebrew de sus autores. La numeración se mantiene en 0.6.0 durante el desarrollo. El código y las pruebas sin conexión están disponibles; la compilación completa para Switch 2 y la validación del nuevo gestor en consola siguen pendientes. El paquete original de 0.6.0 no contiene los cambios de esta rama salvo que se vuelva a compilar desde ella.

### Funcionalidades incluidas

- Bibliotecas de Switch 2 y Switch 1, gestión de portadas, favoritos, últimos juegos, inspección de archivos y previsualización multimedia.
- Doce sistemas emulados, incluida Nintendo 3DS; núcleos integrados y externos, estados de guardado y opciones por juego donde estén disponibles.
- Explorador de la SD, transferencias USB/MTP y Wi-Fi/FTP, volcado de cartuchos propios de Switch 2 y copia de solo lectura de la NAND, tal como se describe a continuación.
- **Novedad:** instalación y actualización de cinco proyectos multimedia y cinco servicios de streaming (PS Plus en desarrollo), comprobación al arrancar, comprobaciones manuales por aplicación, cola selectiva, progreso en directo, gestión de NRO/ZIP, integridad y recuperación.
- Se conserva la interfaz original de Aurora y el soporte de español, inglés y japonés; los controles, avisos y errores del gestor utilizan las mismas tablas de idioma.

## Primeros pasos

1. [Compila Aurora desde esta rama](#compilar) para probar el nuevo gestor, o utiliza un paquete para la SD de confianza para la 0.6.0 original. Haz una copia de la tarjeta y las partidas antes de actualizar.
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
| Juego en la nube | <kbd>A</kbd> Abrir o instalar · <kbd>X</kbd> Gestionar cliente · <kbd>Y</kbd> Comprobar todos · <kbd>B</kbd> Volver |
| Multimedia | <kbd>A</kbd> Abrir o instalar · <kbd>X</kbd> Gestionar la app oficial seleccionada · <kbd>Y</kbd> Comprobar todas · <kbd>B</kbd> Volver o cancelar |
| Volcar juego | <kbd>A</kbd> Volcar · <kbd>B</kbd> Cancelar durante el volcado |
| Ficha de Switch 2 | <kbd>L</kbd> / <kbd>R</kbd> Cambiar de pestaña · <kbd>R3</kbd> Ajustes del juego · <kbd>X</kbd> Verificar SHA-256 en **Integridad** |
| Ajustes | Arriba / abajo y <kbd>A</kbd> Idioma (español, inglés o japonés; se pregunta la primera vez que se abre NUPlay), portadas o lista, animaciones (también la intro, que se salta con cualquier botón), renderizador e [icono de NUPlay en el menú HOME](../home-icon/README.md) · <kbd>X</kbd> Animaciones · <kbd>Y</kbd> Renderizador al reiniciar |

## Multimedia

Se conserva la estantería multimedia original de la 0.6.0: detecta las aplicaciones de la microSD, lee los nombres e iconos de sus NRO y las abre como aplicaciones homebrew independientes; al cerrarlas se vuelve a hbmenu. El nuevo gestor amplía esa misma interfaz, sin alterar la estética de Aurora.

### Aplicaciones oficiales

Las cinco aparecen en el catálogo, aunque no estén instaladas. Las publicaciones se consultan en los repositorios oficiales de sus autores, no en un servidor de NUPlay.

| Aplicación | Función | Ruta predeterminada de instalación nueva |
| --- | --- | --- |
| [OunceTube](https://github.com/nyathea/ouncetube) | YouTube | `/switch/ouncetube/ouncetube.nro` + `libcobalt.img` |
| [KaiTube](https://github.com/Sank-kab/KaiTube) | YouTube | `/switch/KaiTube.nro` |
| [KaiVideo](https://github.com/mizuiroame/kaivideo) | Vídeo | `/switch/kaivideo/KaiVideo.nro` |
| [KaiPlayer](https://github.com/mizuiroame/kaiplayer) | Música | `/switch/kaiplayer/KaiPlayer.nro` |
| [KaiRadio](https://github.com/mizuiroame/kairadio) | Radio | `/switch/kairadio/KaiRadio.nro` |

Los diez clientes gestionados deben contar con el marcador OUN0 de Switch 2; las copias conocidas incompatibles o dañadas se muestran para reparar. Se mantienen las rutas detectadas de las instalaciones reconocidas existentes. Cualquier otro NRO compatible y de confianza puede copiarse en `/switch/NUPlay/multimedia/` y abrirse, pero no se actualiza automáticamente. Un PNG o JPG con el nombre del NRO en esa carpeta permite personalizar su icono.

### Instalar o actualizar

1. Abre **Multimedia**, selecciona una aplicación oficial no instalada y pulsa <kbd>A</kbd>, o selecciona una instalada y pulsa <kbd>X</kbd> para comprobarla y gestionarla.
2. Revisa la versión actual y última estable compatible, el repositorio oficial, el tamaño de descarga, el espacio libre de la SD, el formato del paquete y la comprobación de integridad disponible.
3. Pulsa <kbd>A</kbd> para confirmar la instalación o actualización; <kbd>B</kbd> cierra el diálogo. <kbd>Y</kbd> vuelve a comprobar la aplicación seleccionada dentro de su ventana de gestión.
4. Sigue el progreso y espera a que finalicen la verificación, extracción si procede e instalación. La aplicación queda disponible en la estantería.

### Comprobación de actualizaciones y cola selectiva

- Al arrancar, Aurora consulta en segundo plano los diez repositorios de los autores (cinco de Multimedia y cinco de Juego en la nube). Si una versión instalada reconocida es más antigua, el aviso muestra la versión actual, la nueva y el tamaño de descarga. No se instala nada sin autorización.
- Pulsa <kbd>X</kbd> para marcar o desmarcar una actualización, <kbd>A</kbd> para instalar las seleccionadas de forma secuencial o <kbd>B</kbd> para posponer el aviso. En la estantería Multimedia, <kbd>Y</kbd> vuelve a escanear el catálogo y comprueba los cinco proyectos.
- Las versiones instaladas se leen de los metadatos NRO o de una etiqueta de publicación registrada localmente y vinculada al archivo. Las versiones desconocidas solo se sustituyen con confirmación expresa; no se vuelve a una versión inferior.

### Progreso en directo

El diálogo muestra la aplicación, el cambio de versión, la posición en la cola, los bytes recibidos y totales, el porcentaje y la barra de progreso, la velocidad de descarga, el tiempo transcurrido, el tiempo estimado restante y la fase de descarga, verificación, extracción o instalación. Se puede cancelar la descarga o extracción; la sustitución final de los archivos no se puede interrumpir desde el diálogo.

### Paquetes NRO y ZIP, integridad y recuperación

- Los NRO publicados directamente se instalan sin extracción. Los ZIP compatibles se descargan temporalmente y se extrae únicamente el ejecutable reconocido y sus recursos necesarios. OunceTube requiere `ouncetube.nro` y `libcobalt.img`; se conserva este último porque es imprescindible para ejecutar la aplicación.
- Se exige HTTPS y una URL oficial de publicación de GitHub. Se verifica SHA-256 del recurso (o de un manifiesto SHA256SUMS publicado) cuando está disponible; en caso contrario se comprueban el tamaño y la estructura NRO. Las entradas ZIP también se verifican mediante CRC. Se rechazan publicaciones no compatibles o ambiguas, ZIP64, archivos cifrados y rutas inseguras.
- Se comprueba el espacio libre, se preparan los nuevos archivos y se utilizan copias de seguridad y un marcador de transacción para recuperar sustituciones interrumpidas. El ZIP descargado y los temporales se eliminan al terminar o durante la recuperación. No se borran configuraciones ni archivos ajenos a la instalación.
- Detén las transferencias FTP/USB activas antes de instalar. Los errores se registran en `/switch/NUPlay/multimedia.log`. Si la publicación oficial no está disponible o falla la comprobación de red, la aplicación instalada sigue disponible.
- La interfaz nueva utiliza las tablas de inglés, español y japonés de Aurora. [Guía de Multimedia en japonés](MULTIMEDIA.ja.md).

### Estado de validación

El analizador de publicaciones, comparación de versiones, validación NRO, extracción ZIP (incluidos múltiples bloques comprimidos), CRC, cancelación y recuperación de transacciones han superado pruebas sin conexión. El 01/01/2027 el gestor real instaló las cinco publicaciones de sus autores en una SD simulada: OunceTube v0.15.2 (ZIP y recurso adicional), KaiTube v1.1.0, KaiVideo v1.18.0, KaiPlayer v1.8.0 y KaiRadio v1.7.0. Las cinco superaron las comprobaciones SHA-256 publicada, OUN0 y limpieza de temporales. Se descargaron de nuevo después de marcar el registro de versión local como v0.0.0; la sustitución restauró la etiqueta actual, conservó la configuración de prueba y reprodujo los hashes, incluido el recurso de OunceTube. Se prueba la descarga y sustitución reales, no los binarios históricos ni su arranque en consola. Comando: `python3 tests/test_cloud_live.py --group multimedia --install --replace`. Pendientes la compilación completa y las pruebas en Switch 2.

Pruebas del gestor sin conexión (Linux/WSL, compilador C y cabeceras de desarrollo de zlib): `python3 tests/test_multimedia.py`. Para comprobar cobertura de los tres idiomas y los caracteres de la fuente japonesa: `python3 tests/test_multimedia_languages.py`.

## Juego en la nube

Nueva entrada lateral independiente de Multimedia, con los mismos colores, tarjetas, foco táctil y controles de Aurora. Los clientes son homebrew de terceros: **no son aplicaciones oficiales de Microsoft, NVIDIA ni Sony**. NUPlay no incluye sus binarios ni solicita contraseñas; descarga las publicaciones de sus autores y el inicio de sesión se realiza dentro de cada cliente.

| Servicio | Cliente y repositorio de Switch 2 | Destino de instalación |
| --- | --- | --- |
| Xbox Cloud Gaming | [Green-NX](https://github.com/davidkalil10/green-nx_switch-2/releases) | `/switch/green-nx/green-nx-switch2.nro` |
| GeForce NOW | [Switch2NOW](https://github.com/davidkalil10/Switch2NOW/releases) | `/switch/SwitchNOW/SwitchNOW-switch2.nro` |
| PlayStation Remote Play | [Akira](https://github.com/chiaki-ng/akira-ounce/releases) | `/switch/akira/akira.nro` |
| Moonlight / Sunshine | [Super Moonlight NX2](https://github.com/davidkalil10/super-moonlight-nx2/releases) | `/switch/moonlight-nx2/moonlight-nx2.nro` |
| PlayStation Plus Cloud Gaming | [Con-NX2](https://github.com/amariscalc/Con-NX2) — en desarrollo; solo releases estables | `/switch/con-nx2/con-nx2.nro` |

- **A** abre o inicia la instalación individual, **X** gestiona la aplicación y **Y** comprueba los cinco servicios de la sección. La comprobación de arranque incluye ambos catálogos y permite seleccionar las actualizaciones. No se instala nada sin autorización.
- Se muestran versiones (incluidas las etiquetas con sufijos de Switch 2), tamaño, espacio libre y progreso. Las descargas de Switch 1 no se eligen; se aceptan los NRO explícitos para Switch 2 o ZIP compatibles con un NRO identificable. Se comprueba SHA-256 cuando se publica, se eliminan los temporales y se conservan los datos de las cuentas. Antes de instalar o lanzar cualquiera de los clientes gestionados también se comprueba la cabecera interna OUN0 de libounce (plataforma 2, versión 1). Las copias incompatibles o dañadas se muestran para su reparación; una copia manual con OUN0 válido puede abrirse sin registro de instalación. Si la publicación más reciente no incluye un archivo compatible, se buscan hasta 15 publicaciones recientes, omitiendo borradores y versiones preliminares marcadas como tales en GitHub.
- Green-NX y Switch2NOW permiten streaming directamente desde el servicio, según la cuenta, región, juegos y plan. Green-NX publica actualmente una compilación preliminar aunque GitHub la marca como publicación normal; es experimental. Akira necesita una PS4 o PS5 propia: no es PS Plus Cloud Gaming. Super Moonlight NX2 necesita un PC con Sunshine; su Tailscale opcional pertenece al cliente externo, no a Aurora. Si AV1 falla, selecciona H.264 en Moonlight.
- Se necesitan una conexión estable, cuentas y derechos de acceso válidos y un entorno homebrew compatible con los clientes. Al cerrar un NRO se regresa a hbmenu, no necesariamente a Aurora. No se han validado el inicio de sesión, el streaming ni el rendimiento real en consola.
- Las carpetas conocidas de Green-NX, SwitchNOW/OpenNOWSwitch, Akira y Moonlight se excluyen del FTP de NUPlay, incluidas sus rutas normalizadas y operaciones de renombrado de los directorios padre. Esto reduce la exposición de credenciales, pero no protege copias guardadas en otras rutas ni el acceso físico o USB/MTP a la SD. No inicies FTP en redes no confiables.

**Validación:** búsqueda acotada de publicaciones compatibles, cabecera OUN0, pruebas de selección de plataforma y ZIP, comparación de versiones, separación de catálogos, selección de actualizaciones y protección FTP; se han instalado en Linux, en una SD simulada, los cuatro NRO oficiales de sus respectivos autores y los ZIP de Akira y Moonlight, verificando SHA-256, OUN0 y limpieza. La interfaz está disponible en español, inglés y japonés. Quedan pendientes la compilación completa de la rama y las pruebas del gestor en consola. Repite las pruebas de descarga en un directorio temporal con `python3 tests/test_cloud_live.py --install --zip`. Véase [guía técnica y estado de PS Plus](CLOUD_GAMING.md) y [guía japonesa](CLOUD_GAMING.ja.md).

### PS Plus Cloud Gaming · experimental

[Con-NX2 0.0.8](https://github.com/amariscalc/Con-NX2#readme) incorpora un modo autónomo sin PC ni PS5 propia. En Con-NX2, pulsa **A** para iniciar sesión, selecciona un título de PS5 de tu biblioteca y pulsa **A** para solicitar una partida. Sony determina si puedes jugar en la nube. **PLUS** cancela la espera y **L + R + PLUS** detiene la reproducción.

Han pasado siete pruebas de sesión simuladas. El acceso real y la reproducción en consola siguen pendientes. La [compilación de la 0.0.8](https://github.com/amariscalc/Con-NX2/actions/runs/53171778535) generó el NRO experimental en el segundo intento y verificó OUN0, NACP 0.0.8 y 64/64 comprobaciones de ABI. NUPlay ofrecerá la instalación y las actualizaciones cuando se publique una versión estable de `con-nx2.nro` con SHA-256.

## Rutas personalizadas y explorador de archivos

<kbd>ZL</kbd> en Switch 2, en Switch 1 o en un emulador abre un explorador en la raíz de la tarjeta, para elegir la carpeta de los juegos de ese sistema. La primera fila de la raíz permite usar la propia raíz de la tarjeta; con un emulador, solo se listan los juegos sueltos en ella, no los de sus carpetas.

- <kbd>A</kbd> abre una carpeta, <kbd>B</kbd> sube, <kbd>X</kbd> usa la carpeta marcada y <kbd>Y</kbd> vuelve a la original. La carpeta elegida sustituye a la de siempre y no se mueve ningún juego. Las partidas, los estados y las BIOS siguen en `/switch/GAMES/emulators/`.
- <kbd>-</kbd> abre las opciones: nueva carpeta, copiar, cortar, pegar y eliminar. Eliminar y sobrescribir piden confirmación, y una copia se puede cancelar. No hay papelera.
- Las carpetas del sistema y de kaiHEN, y las que necesita Aurora, no se pueden eliminar ni cambiar desde ahí. La consola no muestra los nombres con acentos.

## Volcar juego

Muestra el cartucho de Switch 2 insertado y permite volcarlo a un archivo NUP en la carpeta de Switch 2, para abrirlo desde Aurora. Solo para tus propios cartuchos y uso personal.

- El archivo contiene la versión del cartucho. Para incluir una actualización instalada, abre hbmenu sobre ese mismo juego antes del volcado. No se incluye DLC.
- Los cartuchos de Switch 1 no se pueden volcar desde aquí. En caso de error, consulta `/switch/NUPlay/dump-log.txt`.

## Copia de la NAND

**Ajustes, Copia de la NAND** guarda una copia de lectura de la memoria interna de la consola en `/NAND/<fecha>/` de la SD. No permite restaurarla. La parte esencial (arranque y calibración) ocupa menos de 100 MB; la copia completa depende del espacio utilizado previamente en la consola. Se omite lo que nunca se ha utilizado y se divide el resto en partes inferiores a 4 GB, verificadas al escribirlas.

- Se puede interrumpir y continuar posteriormente. Si se llena la tarjeta, traslada las partes terminadas al ordenador y continúa.
- Para verificarla: `shasum -a 256 -c SHA256SUMS`. Para unir las partes: `zstd -dc USERDATA.*.zst > USERDATA.bin` (238 GiB).
- La partición principal está cifrada con claves que permanecen en la consola. No compartas la copia de tu consola.

## Memoria para juegos de Switch 2

Un juego utiliza la memoria gráfica y del sistema del título sobre el que se ha abierto Aurora; algunos pueden cerrarse al arrancar por falta de memoria. El icono de Aurora en HOME ya solicita suficiente memoria. Desde hbmenu, Aurora avisa cuando un juego podría necesitar más y puede preparar el juego sobre el que está abierto. Es necesario cerrarlo y volverlo a abrir una vez por juego. Se escribe `/kaihen/contents/<title id>/exefs/main.npdm`; también se aplica al ejecutar normalmente ese juego con kaiHEN. Elimina ese archivo para deshacerlo.

## Juegos de Switch 1 sin donante (experimental)

En las opciones de un juego de Switch 1, **Modo: directo (prueba)** inicia su NSP o XCI sin desempaquetarlo ni utilizar un juego instalado como sustituto. Requiere tus propias claves en `/switch/prod.keys` y solo admite juegos de 64 bits. El modo donante continúa siendo el predeterminado.

## Transferencias

> [!WARNING]
> El servidor FTP da acceso a la SD salvo las carpetas conocidas de los clientes de nube, acepta cualquier credencial y transmite sin cifrar: quien esté en la misma red puede leer, cambiar y borrar archivos. Sigue activo en el resto de Aurora hasta que lo detienes, abres un juego o sales. Usa una red de confianza y detenlo al terminar.

- **USB / MTP** — Conecta un cable USB de datos al puerto USB-C inferior de la consola (ni el superior ni el dock), pulsa <kbd>X</kbd> para elegir MTP y <kbd>A</kbd> para iniciarlo. La SD aparece en el ordenador como "Nintendo Switch 2". El USB sigue activo mientras usas el resto de Aurora y se detiene al salir o al abrir un juego en otro NRO. Mientras copia se ven el nombre del archivo, una barra de progreso, la velocidad y el tiempo que falta, y el porcentaje en la barra lateral de las demás pantallas. <kbd>Y</kbd> cancela la copia, borra el archivo a medias y reinicia la conexión. Espera a que termine la escritura antes de desconectar. Un archivo que no cabe se rechaza antes de copiarlo, y la pantalla dice cuánto espacio liberar.
- **Wi-Fi / FTP** — En **Transferir**, pulsa <kbd>A</kbd> para iniciarlo o detenerlo. Usa el modo pasivo y la dirección que aparece en pantalla. Se ve la SD, también las carpetas ocultas salvo las rutas protegidas de clientes en la nube, y se pueden copiar archivos en los dos sentidos, crear carpetas, renombrar y borrar. Los juegos `.nup` van en `/switch/GAMES/`. Funciona por el puerto `21`, el habitual de FTP, o por el `1337` o el `5000` si el 21 no está disponible. Un `.nup` que no cabe se rechaza nada más empezar; con los demás archivos, la pantalla avisa cuando la tarjeta está casi llena.

## Compilar

Utiliza **Linux o WSL2** con Bash, Git, Python 3, Docker y `sha256sum`. La compilación requiere conexión a Internet y una imagen Docker local con la etiqueta `ounce-devkit`. En WSL2, trabaja dentro de tu carpeta personal de Linux para agilizar el acceso a los archivos.

<details>
<summary>¿Primera compilación? Prepara la imagen Docker</summary>

Crea una vez la imagen del [entorno de desarrollo](https://github.com/ouncebrew/ounce-devkit) fuera del repositorio de NUPlay.

```bash
git clone --depth 1 https://github.com/ouncebrew/ounce-devkit.git
docker build -t ounce-devkit ./ounce-devkit
```

La compilación requiere devkitA64, libounce, portlibs de Switch 2 y bibliotecas estáticas de FFmpeg, libcurl y zlib. El [identificador registrado](build/toolchain.txt) corresponde al entorno del autor. Una imagen nueva puede diferir.

</details>

```bash
git clone --depth 1 --branch feature/cloud-gaming https://github.com/amariscalc/NUPlay.git
cd NUPlay
docker image inspect ounce-devkit --format '{{.Id}}'
python3 tests/test_package_sd.py && JOBS=6 bash switch2.sh
```

Las ocho [pruebas locales](../tests/test_package_sd.py) usan archivos sintéticos. Después, [switch2.sh](../switch2.sh) compila los núcleos, Aurora, PSP, PS2, RetroArch con Flycast y Toronja. Genera los dos ZIP y comprueba sus sumas SHA-256. Cada ejecución guarda sus registros en `build/run-*/`.

Si ya tienes el repositorio, descarga los cambios y cambia a `feature/cloud-gaming` antes de compilar. Ejecuta `python3 tests/test_multimedia.py` por separado para las nuevas pruebas sin conexión (requiere un compilador C y cabeceras de desarrollo de zlib).

### Contenido de dist/

Estos son los nombres de los archivos esperados al compilar la rama; todavía no se ha publicado un nuevo paquete SD precompilado con esta funcionalidad.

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

**¿Biblioteca vacía?** Revisa la carpeta y la extensión y pulsa <kbd>Y</kbd>. Si falta un componente de emulación, comprueba que extrajiste el ZIP completo de la SD. En **Multimedia**, puedes instalar una aplicación oficial no instalada con <kbd>A</kbd>. Si falla la compilación, [abre una incidencia](https://github.com/amariscalc/NUPlay/issues) con el commit, el ID de la imagen Docker, la fase y el primer error relevante. Elimina los datos personales de los registros.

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
