# Aurora 0.5.2 · Expositor y controles
Extrae AuroraExtras en la raíz de NUPlay. Desde esa raíz, en WSL, ejecuta una vez
`python3 AuroraExtras/extras.py` y después `bash aurora-052-wsl.sh`.
Requiere el generador 0.5.2 con Game Settings ya aplicado. Conserva AuroraExtras junto al script en futuras compilaciones. Para deshacer el cambio, restaura build-nuplay-0.5.2-aurora.sh.pre-extras sobre el generador y recompila. Si falla el parche, no uses el ZIP de una compilación anterior como resultado nuevo.

## Portadas
Para Switch y Switch 2, crea la carpeta switch/GAMES/covers en la SD. Usa el nombre del archivo sin su última extensión, por ejemplo Demo.nup y covers/Demo.jpg. Las dos bibliotecas comparten nombre y carpeta. Para cada emulador usa su propia carpeta covers y el nombre del juego mostrado por Aurora. Se admiten JPG y PNG. En la vista de cuadrícula las carátulas externas se dibujan con lomo y balda. Al cambiar una portada reinicia Aurora. En la vista de lista se conserva el diseño anterior.

El asistente de PC usa tu propia clave de SteamGridDB, solicitada sin eco. No pegues la clave en el chat ni la guardes en el repositorio. Selecciona un juego y después la imagen mediante el número de la URL. Solo busca imágenes 600 × 900. No garantiza que sean escaneos oficiales. No sobreescribe portadas. Si no hay acceso a la API, copia tus imágenes en esas mismas rutas. Las portadas personales se mantienen fuera del ZIP de distribución.
Ejemplo con una carpeta local de preparación creada por ti

    mkdir -p arte/switch/GAMES
    python3 AuroraExtras/covers.py arte/switch/GAMES "Demo [123]" "Demo"

El primer nombre es el nombre de destino sin extensión y el segundo es la búsqueda. Copia la carpeta covers resultante en switch/GAMES de la SD. Para los emuladores cambia la carpeta de preparación por la de la plataforma.

## Ajustes
Desde la ficha NUP pulsa el stick derecho. L y R cambian de perfil. Los perfiles de FPS solo cambian el límite. Diagnostics conserva los ajustes de rendimiento que había al abrir el menú o después de una edición manual. Para combinar ambos, guarda primero el límite con A y vuelve a entrar. Economy, Balanced y Smooth fijan un límite de 30, 40 y 60 respectivamente. Diagnostics activa overlay, FPS, panel y gráficas. Default quita las 16 preferencias manuales. Un límite no garantiza el rendimiento. Usa las flechas para ajustar cada valor. A guarda y B cancela. Haz copia de game.cfg y las partidas antes de probar.

## Ratón experimental
Mueve un Joy-Con 2 para mostrar el cursor. Clic principal usa las zonas táctiles. El secundario envía B si el dispositivo lo ofrece. En ajustes, clic en el perfil lo cambia, clic en una fila avanza un valor y clic en la línea inferior de controles guarda. Usa el mando para cancelar. Tras tres segundos de inactividad se oculta el cursor. Si la inicialización de Nmouse falla continúa disponible el mando.


## Plugins desde la SD
En switch/NUPlay/plugins copia example.ini.disabled como un nuevo archivo con extensión .ini. Cambia enabled a true. Instala tú mismo el NRO de confianza indicado por nro, con ruta absoluta bajo /switch/. Solo se admite el protocolo de RetroArch que recibe un argumento de ruta de juego sin prefijo sdmc. No se descargan ni incluyen emuladores adicionales. tag debe tener de 2 a 6 mayúsculas o cifras y no coincidir con sistemas ya instalados. Las extensiones deben ir separadas por comas sin espacios. Usa nombres ASCII y rutas sin espacios. El directorio de juegos es switch/GAMES/emulators/TAG. Cierra y abre Aurora para actualizar la lista. Se aceptan los primeros dos registros válidos al ordenar por nombre hasta 32 INI. No importa archivos de nx2-flow. Las configuraciones antiguas habilitadas en AuroraExtras/plugins y sus NRO deben copiarse a la SD manualmente.

## Expositor y catálogo
La caja seleccionada aumenta de tamaño y se eleva en 180 ms si las transiciones están activas. La animación es 2D. Para buscar portadas que falten con la SD montada, cambia la ruta en este ejemplo.

    python3 AuroraExtras/catalog.py /mnt/e/switch/GAMES

El asistente de PC permite elegir título e imagen. Busca extensiones habituales en la raíz y un nivel inferior, y en cada carpeta de plataforma con un nivel inferior. Omite las imágenes existentes en covers. Los nombres con varias extensiones o juegos en varias partes pueden necesitar selección manual. No incluye un cliente HTTPS para consola.
