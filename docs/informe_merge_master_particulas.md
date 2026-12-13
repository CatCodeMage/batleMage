# Integración de origin/master en particulas_efectos

## A. Estado inicial

| Dato | Valor |
| --- | --- |
| Rama activa | particulas_efectos |
| HEAD | 715bdace24ad302b56ae0b30b4258f7b6894d17e |
| MERGE_HEAD y origin/master | 26ed3aa2609da69ce9959fe86178c6e6e8e6bbee |
| Ancestro común | 3419eb34c2d47352a3783b7d4725b07270c2112f |
| Índice inicial | 8 archivos con tres etapas, 25 eliminaciones de assets preparadas y el resto de incorporaciones automáticas |

Se leyeron la auditoría histórica, su estabilización y las tres etapas para cada conflicto. Se guardó la referencia inicial del índice y del árbol de trabajo antes de editar el código.

## B. Resolución de los ocho conflictos

| Archivo | Rama de partículas | master | Resolución | Validación |
| --- | --- | --- | --- | --- |
| db/assets.json | Identificadores jugables, alias kaykit y carga bajo demanda | Catálogo actualizado, maga_kaykit y alias de hit | Se conservaron las entradas y animaciones de master, la carga bajo demanda y kaykit para replays existentes | JSON sin duplicados, rutas locales y modelos de ambas convenciones probados |
| posibleProyecto/hechizosGestor.cpp | Eventos del disparo, proyectil, zona, contacto, rebote y fin | Homing, duración de proyectiles y zonas, gravedad, zigzag, Frost Nova y cartas de reinicio | El cálculo de homing y el registro de la primera carta exitosa comparten el lote. Se conserva el orden de eventos que usa los IDs antes de devolverlos al pool | Casos de proyectiles, homing, rebotes, impactos y zonas |
| posibleProyecto/jsonManager.cpp | Carga de JSON desde el replay ya leído, estilos y modelo explícito | Modificadores nuevos, formas de zonas, fases de Frost Nova y Arcane Ray, IDs sintéticos | Carga de ambos formatos de modelo usando el catálogo de master y la escala de la entidad. Se conservan las dos secciones de partículas y la lectura de zonas | Replays antiguos, modernos y con modelo en entity |
| posibleProyecto/main.cpp | Replay explícito y CLI de la demostración ambiental | Música, sonidos 3D y arranque sin la web antigua incrustada | Se conserva el arranque de audio de master junto con la selección del replay que acaba de generarse, incluido el temporal de la demo | CLI real, generación integrada y audio en tiempo real |
| posibleProyecto/personaje.cpp | Observación de vida efectiva, fuente y tipo de daño | Acceso al tipo y modelo del combatiente | Se mantienen los callbacks de vida y los tres accesores, sin cambiar el cálculo de daño y curación | Pruebas de daño, muerte, curación efectiva y selección de modelos |
| posibleProyecto/posibleProyecto.vcxproj.filters | Grupos de partículas, animaciones y tests | Audio, VFX y retirada de la web anterior de C++ | Se conservaron los filtros y se sincronizaron con la lista de archivos compilados. Se quitaron duplicados de la combinación automática y referencias a webPage | XML válido y 157 entradas de archivo únicas e iguales entre proyecto y filtros |
| posibleProyecto/simulationData.cpp | Carga bajo demanda, desintegración, reproducción y niebla por cámara | Interfaz, exportación MP4 y mezcla offline | Un avance de partículas por tick también en exportación, un dibujo por vista y el mismo indicador de descarga. La exportación restaura pausa, framebuffer de lectura/escritura y viewport | OpenGL en una y dos vistas, historial, retroceso y exportación |
| src/CombatSimulation.cpp | Varita animada, pisadas, observadores y registro del replay | Homing, bloqueo de fire_wall, duraciones de VFX nuevas y modelo de configuración | Las mecánicas de master quedan en su flujo. El modelo seleccionado se usa para la pose y se escribe en model, con entity como referencia de equipo y compatibilidad para los replays de master | Combates generados, replays de ambos formatos y revisión de fotogramas |

## C. Fusiones automáticas

Se revisaron las interfaces y el flujo de proyectiles, zonas, colisiones, perfiles de cartas, selección de entidades y exportación, así como IceLanceVFX, drawObjects, shaders, CombatPanel, PruebaHechizos, miniaudio y los nuevos archivos web. IceLanceVFX.cpp/.h, drawObjects, shaders, las implementaciones de Collision y CombatManager, CombatPanel, Mp4Exporter y la web conservaron el resultado automático. La resolución manual se concentró en los puntos de conexión.

La pasada adicional de partículas en exportación procedía de una versión anterior del flujo y era redundante con drawSceneInViewport. El arnés también comprobó que la salida de la exportación volviera al framebuffer del llamador.

## D. Assets y datos

- Se inventariaron **755 archivos locales** antes de recuperar los assets eliminados. La copia de seguridad fuera del repositorio se guardó bajo la carpeta temporal de esta sesión como **BattleMage-assets-715bdace-pre-merge**. Se verificaron los hashes SHA-256 de los 755 archivos tanto en la copia como en el árbol de trabajo final.
- Los **25 archivos** que Git había retirado físicamente se recuperaron desde HEAD con escritura exclusiva, sin sobrescribir ninguna copia local. Son cuatro archivos de dagger y 21 de fireball_vfx. Se comprobó su hash de objeto Git contra HEAD.
- La regla existente para posibleProyecto/[Aa]ssets sigue vigente. Se quitaron sus tres excepciones de fireball_vfx para que el paquete quede local. El índice conserva las 25 eliminaciones. Las texturas versionadas de partículas, las licencias en third_party y los recursos web siguen disponibles.
- Todas las rutas de db/assets.json existen localmente. Las referencias de db/characters.json y db/entities.json son válidas. Las cuatro pistas MP3 de web/assets/audio/music están disponibles. Faltan los siete WAV del paquete local de sonidos definidos en db/audio_config.json. La música se comprobó por separado y funciona.
- Los nueve JSON afectados pasaron validación de sintaxis y claves únicas. db/combat_1.json conserva exactamente el fichero integrado automáticamente. El replay archivado de master tiene **3.841 ticks** y carece de las secciones modernas de partículas. Su hash Git es **63c4a1124f99f4f1ce94aced1733e55c3b632e8c**. Se abrió sin regenerarlo.

## E. Funcionalidades y pruebas

| Área | Resultado y cobertura |
| --- | --- |
| Mecánicas de master | Pasaron la selección del objetivo de homing, la exclusión de zigzag para un proyectil naturalmente parabólico, su retención para uno lineal, el bloqueo de un proyectil enemigo por fire_wall, la exclusión del muro aliado, la colocación y duración de Frost Nova y el registro de la carta de reinicio. El arnés de gravedad comprobó meteor, parábola, multicast e identidad de proyectiles |
| VFX de master | Se dibujaron Frost Nova, Arcane Ray y Fire Wall en el modo técnico. Arcane Ray también produjo tres impactos en una simulación normal dedicada. La simulación normal no serializa zonas para el VFX como hace PruebaHechizos, comportamiento presente en ambos padres |
| Web | Sintaxis de todos los JS. Carga y reconstrucción de JSON mediante el código real de la web en los tres modos, incluyendo modelos, cartas, audio, ambiente y configuraciones de aprendizaje. GET de los catálogos y una pista MP3, y tres POST al servidor HTTP con db aislada. El motor ejecutó el JSON generado en modo simulate. La prueba de aprendizaje cubre la configuración web, no una sesión de entrenamiento |
| Audio | miniaudio inició en tiempo real y reprodujo las cuatro pistas. AudioMixer generó 24.000 pares de muestras para 0,5 s con señal audible en la mezcla. Falta validar los SFX audibles porque los WAV locales no están disponibles. La web conserva el selector y su vista previa. La ruta nativa conserva main_theme, tal como venía en master |
| Varitas, personajes y suelo | Pasaron las pruebas geométricas de las 12 varitas skinned, los controles rígidos, la descarga de fire_ball, el multicast y la interrupción de cast. Los replays registraron Kaykit, Scarlet Mage y Trump en sus modelos correctos, además de daño, cenizas, polvo, rebotes y focos. El caso de suelo tuvo cinco impactos tipados de rebote de fire_ball. La curación efectiva pasó en el caso controlado |
| Pisadas y ambiente | Se conservaron las pruebas de apoyos y rumbos. Se comprobó FootstepDust en el replay y se ejecutó el binario real con --prueba-ambiente --niebla=0.5 --solo-replay. El combate desde la web conservó sus campos ambientales sin activar emisores por defecto. El modo de demostración mostró las cuatro familias en OpenGL |
| Replay y cámaras | Se cargaron el archivado de master, un replay antiguo de suelo, uno con model, uno con el modelo dentro de entity y los modernos con ambiente. En T127 el combate mostró 108 instancias en cada una de dos vistas y la demo mostró 97 por vista en T122. Al regresar a T122, solo cambió el panel de cámara. Dos capturas consecutivas en pausa fueron idénticas |
| Exportación | Se exportaron 170 fotogramas a MP4 con pistas H.264 y AAC. El vídeo se generó con partículas, niebla y música. Al volver al tick anterior se conservaron la pausa, el framebuffer y sus 97 instancias. También se comparó la escena antes y después de exportar. Los SFX ausentes se diagnosticaron durante la mezcla. |

## F. Compilación y determinismo

- **Debug x64 y Release x64** mediante MSBuild. Se usó /Z7 temporalmente para los PDB y /LTCG /INCREMENTAL:NO en Release. Quedan advertencias de dependencias y conversiones de VFX preexistentes.
- Pasaron **ocho suites** de Debug x64. ParticleCpuTests, ParticleGLTests, ParticleLogicTests, CombatParticleEventsTests, DamageVFXTests, DeathAshTests, FireBallTrailTests y WandCastTests. También pasaron los arneses de gravedad y de mecánicas y audio de master.
- El combate web con semilla fija 1 se generó dos veces en modo normal y dos veces con la demo. Cada par fue igual byte a byte. El replay normal tiene 4.387 fotogramas y gana player_1. Su SHA-256 es 076bf9eb5f1716048d3cdaebc94efac130b672083eb1181c51b0665ea9e53f15. El ambiente añadió sus propias emisiones y niebla, con los mismos fotogramas de combate, impactos, ganador, IDs y semillas de combate.
- Se compiló por separado el contenido exacto de MERGE_HEAD mediante git archive, con las mismas semillas y configuraciones. En los casos web (4.387 ticks, 4 impactos), suelo (758, 27) y VFX (474, 6), coincidieron fotogramas, impactos, ganador y metadata. Para comparar los fotogramas se excluyeron exclusivamente los campos de identificación visual entity y model.

## G. Evidencia visual

[Capturas del renderizador OpenGL de Battle Mage](evidencias_merge_master_particulas.png)

La lámina reúne primeros planos de las varitas de Kaykit y Trump, pisadas y efectos de combate, ambiente en dos vistas y los tres VFX de zona o proyectil en el modo técnico. Se inspeccionaron las capturas PPM originales. La explosión heredada puede tapar el polvo o los focos rasantes en los primeros fotogramas del impacto. Ese solapamiento y la separación de botas y terreno coinciden con las incidencias anteriores, fuera del alcance del merge.

## H. Incidencias conocidas

| Incidencia | Estado |
| --- | --- |
| healing y self_heal | El combate normal sigue sin consumir la cola Self y no emitió estilos 145 o 146 en el caso dedicado. El efecto de curación efectiva pasó su prueba controlada. El modo técnico de master reporta los Self sin aplicarlos |
| Altura de personajes | Persiste la separación visual entre pies y terreno en la configuración habitual. Las pisadas conservan su proyección al suelo |
| Elementos | parseElement conserva el valor de respaldo Fire para elementos sin caso propio. Pasó el filtro visual de tierra, arcano y veneno para fuego residual |
| flame_wall y fire_wall | flame_wall sigue sin definición de zona propia. El fire_wall de master se comprobó como zona y bloqueo. Frost Nova conserva su zona y VFX |
| Selección de modelos | La configuración de personaje, pose y modelo dibujado coinciden en los casos probados. Se conservó la lectura de ambos nombres de Kaykit |
| Replays mixtos | Siguen los indicadores globales de cenizas y descarga. Su corrección requiere un contrato de acontecimientos separado |
| Último tick vivo | Sigue siendo un comportamiento aceptado. La prueba de pausa, reinicio y carga de otro replay pasó |

## I. Modificaciones adicionales

- **.gitignore**. Retiradas las excepciones de fireball_vfx para conservar esos recursos solo localmente.
- **posibleProyecto.vcxproj**. AudioMixer.h se registra como encabezado, ya que el código de audio se compila en AudioMixer.cpp.
- **AudioManager.cpp, AudioMixer.cpp y Paths.h/.cpp**. El motor y el mezclador conservan primero la ruta local de cada sonido y pueden recurrir a la misma biblioteca publicada por la web. Esto resuelve la diferencia entre el directorio de trabajo de C++ y la raíz que usa la página.
- **Informe y lámina de capturas**. Entrega de la validación. Los ejecutables, replays, logs y clips MP4 de prueba quedan en build, fuera del índice.

## J. Estado final de Git

Las resoluciones están en el directorio de trabajo. El índice real conserva las ocho entradas sin fusionar porque Git devuelve permiso denegado al crear .git/index.lock. Un índice separado de comprobación pudo preparar las resoluciones, quedó sin entradas unmerged y conservó las 25 eliminaciones. git diff --check señala los finales CRLF del bloque incorporado de personaje.cpp, que coinciden con la codificación de línea presente en ambos padres. La misma comprobación con cr-at-eol pasa en el árbol de trabajo. git diff --cached --check advierte también sobre espacios de master en archivos incorporados, incluido miniaudio. Se conservaron esos cambios sin reformatear las fuentes.

Desde la raíz del repositorio, ejecutar en PowerShell

```powershell
$archivos = @(
    '.gitignore', 'db/assets.json',
    'posibleProyecto/hechizosGestor.cpp', 'posibleProyecto/jsonManager.cpp',
    'posibleProyecto/main.cpp', 'posibleProyecto/personaje.cpp',
    'posibleProyecto/posibleProyecto.vcxproj.filters', 'posibleProyecto/simulationData.cpp',
    'src/CombatSimulation.cpp', 'posibleProyecto/posibleProyecto.vcxproj',
    'posibleProyecto/AudioManager.cpp', 'posibleProyecto/AudioMixer.cpp',
    'posibleProyecto/Paths.cpp', 'posibleProyecto/Paths.h',
    'docs/informe_merge_master_particulas.md', 'docs/evidencias_merge_master_particulas.png'
)
git add -- @archivos
git ls-files -u
git diff --name-only --diff-filter=U
git diff --check
git diff --cached --check
git status
```

Después de confirmar que las dos consultas de conflictos no muestran entradas y revisar el índice, el usuario puede crear su commit con `git commit -m "Merge origin/master into particulas_efectos"`.

## K. Conclusión

Las rutas de combate, partículas, replay, música, web y VFX conservan las funcionalidades verificadas. Los assets locales están disponibles y las eliminaciones siguen preparadas. El paso pendiente del merge es registrar las resoluciones en el índice real desde la terminal del usuario. Las limitaciones previas de curación, representación de zonas en el modo normal y replays mixtos quedan documentadas. La integración posterior del ambiente con web y JSON puede partir de esta rama. HEAD, MERGE_HEAD y master conservan sus referencias. No hubo commit, push ni un segundo merge.
