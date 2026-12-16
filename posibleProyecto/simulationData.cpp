#include "simulationData.h"
#include <imgui.h>
#include "CameraPathPanel.h"
#include "MontageFile.h"
#include <algorithm>
#include "FileDialog.h"
#include "CombatSimulation.h"
#include "skeleton_animation/DeathDissolve.h"
#include <utility>
#include <unordered_set>

namespace {
	constexpr float VIEW_NEAR_PLANE = 0.1f;
	constexpr float VIEW_FAR_PLANE = 300.0f;   // con 100 se cortaria el mapa visto desde lejos, deberia leerse del mapa, luego lo ajustamos
	constexpr const char* DEFAULT_MONTAGE_FILE = "db/montaje.json";   // solo lo que propone la ventana: se puede elegir otro
	constexpr FileTypeFilter MONTAGE_FILE_TYPE{ ".json", "Montaje (JSON)" };

	void collectSfxEventsFromReplay(const FramesData& frames, AudioMixer& mixer) {
		std::unordered_set<int> seen;
		std::unordered_map<std::string, double> lastSfxTime;
		const double tick = 1.0 / frames.ticksPerSecond;
		constexpr double MIN_SFX_INTERVAL = 0.6;

		// 1. Hechizos y zonas en frames.combat
		for (size_t f = 0; f < frames.combat.size(); ++f) {
			const double now = f * tick;
			for (const auto& e : frames.combat[f]) {
				const int audioEntityId = (e.id != INVALID_ENTITY) ? e.id : e.poolIndex;
				if (e.sfxId.empty() || seen.count(audioEntityId)) continue;

				auto it = lastSfxTime.find(e.sfxId);
				if (it != lastSfxTime.end() && (now - it->second) < MIN_SFX_INTERVAL) {
					seen.insert(audioEntityId);
					continue;
				}

				mixer.addSfx(SfxEvent{ e.sfxId, e.transform.pos, now });
				seen.insert(audioEntityId);
				lastSfxTime[e.sfxId] = now;
			}
		}

		// 2. Explosiones de bombas en frames.impacts
		for (const auto& imp : frames.impacts) {
			if (imp.type == "bomb" || imp.type == "poison_bomb") {
				mixer.addSfx(SfxEvent{ "bomb_explosion", imp.position, imp.startTick * tick });
			}
		}

		// 3. Curaciones (healing y self_heal) en frames.particleFrames
		std::unordered_set<uint32_t> healingStyleIds;
		for (const auto& [styleId, style] : frames.particleStyles) {
			if (style.material == "healing_cross" || style.material == "healing_aura") {
				healingStyleIds.insert(styleId);
			}
		}

		if (!healingStyleIds.empty()) {
			for (size_t f = 0; f < frames.particleFrames.size(); ++f) {
				const double now = f * tick;
				for (const auto& burst : frames.particleFrames[f].bursts) {
					if (!healingStyleIds.count(burst.styleId)) continue;

					auto it = lastSfxTime.find("healing");
					if (it == lastSfxTime.end() || (now - it->second) >= MIN_SFX_INTERVAL) {
						mixer.addSfx(SfxEvent{ "healing", burst.position, now });
						lastSfxTime["healing"] = now;
					}
					break;
				}
			}
		}
	}
}

void simulationData::createDefaultSceneCameras() {
	characterIds = characterIdsIn(framesInfo.combat.front());
	const int firstCharacter = characterIds.size() > 0 ? characterIds[0] : NO_CHARACTER;
	const int secondCharacter = characterIds.size() > 1 ? characterIds[1] : firstCharacter;

	sceneCameras = {
		makeSceneCamera(SceneCameraType::Free,         firstCharacter),
		makeSceneCamera(SceneCameraType::Duel,         firstCharacter),
		makeSceneCamera(SceneCameraType::FollowBehind, firstCharacter),
		makeSceneCamera(SceneCameraType::FollowBehind, secondCharacter),
		makeSceneCamera(SceneCameraType::FollowFront,  firstCharacter),
		makeSceneCamera(SceneCameraType::FirstPerson,  secondCharacter),
		makeSceneCamera(SceneCameraType::WholeMap,     firstCharacter),
		makeSceneCamera(SceneCameraType::Overhead,     firstCharacter),
	};
}

void simulationData::changeLights(std::vector<SceneLight>& newLights) {
	lights = newLights;
}

std::vector<SceneLight> simulationData::setLights() {
	std::vector<SceneLight> sceneLights;
	sceneLights = map.m_lights;

	// se deja asi por si hay que cargar luces dinamicas

	return sceneLights;
}

void simulationData::init(GLFWwindow* window, const std::filesystem::path& replay) {
	// Leer musica principal desde combat_1.json
	if (std::ifstream f(dataPath("db/combat_1.json")); f.is_open()) {
		nlohmann::json j;
		f >> j;
		if (j.contains("metadata") && j["metadata"].contains("music") && j["metadata"]["music"].is_string()) {
			musicTrack = j["metadata"]["music"].get<std::string>();
		}
	}

	std::ifstream replayStream(replay);
	if (!replayStream) throw std::runtime_error("no se puede abrir " + replay.string());
	const auto replayData = nlohmann::json::parse(replayStream);
	std::unordered_set<std::string> combatants;
	for (const auto& frame : replayData.at("frames")) {
		for (const auto& record : frame) {
			if (record.size() <= 3 || !record[3].is_object()) continue;
			const auto entity = record[3].find("entity");
			if (entity != record[3].end() && entity->is_string()) combatants.insert(entity->get<std::string>());
			const auto model = record[3].find("model");
			if (model != record[3].end() && model->is_string()) combatants.insert(model->get<std::string>());
		}
	}
	shadows.procesInit();
	const std::string lightingFragment = makeLightingFragmentSource(shadows.shadowLimit());
	textures.init();
	if (!g_pruebaHechizosMode) {
		skinnedRenderer.initialize(lightingFragment.c_str());
	}
	loadAssetManifest(dataPath("db/assets.json"), libMesh, libModel, libMaterial, textures,
		skinnedRenderer.maxBones(), g_pruebaHechizosMode, combatants);
	iceLanceVfx.init(libMesh, textures, libMaterial);

	map.load(mapDataPath(), libModel);

	lights = setLights();

	program = setShaders(lightingFragment.c_str());
	 
	renderer.init(program);
	keysInput.init(window);

	framesInfo = generateCombat(libModel, replay, replayData);
	createDefaultSceneCameras();

	if (!framesInfo.particleFrames.empty()) {
		using namespace bm::particles::presets;
		// Un catalogo puede incluir estilos que nunca se emitieron en el combate.
		for (const auto& frame : framesInfo.particleFrames) {
			for (const auto& burst : frame.bursts) {
				hasFireBallRelease |= burst.styleId == FireBallReleaseFlash;
				hasDeathAsh |= burst.styleId == DeathAshChar || burst.styleId == DeathAshFlake || burst.styleId == DeathAshDust;
			}
			if (hasFireBallRelease && hasDeathAsh) break;
		}
		bm::particles::ParticleMaterialTable particleMaterials;
		const auto loadMaterials = [&](const auto& names) {
			for (const std::string_view material : names) {
				const std::string name(material);
				const bool used = std::any_of(framesInfo.particleStyles.begin(), framesInfo.particleStyles.end(),
					[&](const auto& entry) { return entry.second.material == name; });
				if (!used) continue;
				const auto file = dataPath("posibleProyecto/sistema_particulas/materiales/" + name + ".png");
				const GLuint texture = textures.load(file);
				if (!texture || texture == textures.white()) throw std::runtime_error("No se pudo cargar " + file.string());
				particleMaterials.emplace(name, texture);
			}
		};
		loadMaterials(bm::particles::presets::WandMaterials);
		loadMaterials(bm::particles::presets::FireBallReleaseMaterials);
		loadMaterials(bm::particles::presets::FireBallTrailMaterials);
		loadMaterials(bm::particles::presets::DeathAshMaterials);
		loadMaterials(bm::particles::presets::DamageMaterials);
		loadMaterials(bm::particles::presets::HealingMaterials);
		loadMaterials(bm::particles::presets::GroundMaterials);
		loadMaterials(bm::particles::presets::AmbientMaterials);
		auto particleStylesCopy = framesInfo.particleStyles;
		particleModule.initialize(std::move(particleStylesCopy), std::move(particleMaterials));
	}
	auto particleFramesCopy = framesInfo.particleFrames;
	particleModule.setFrames(std::move(particleFramesCopy), framesInfo.ticksPerSecond);
	visualInterface.init(window);

	constexpr int FIRST_FRAME = 0;
	cameraPath.saveShot(FIRST_FRAME, makeSceneCamera(SceneCameraType::WholeMap, NO_CHARACTER));   // plano por defecto: el mapa entero
}

simulationData::~simulationData() {
	visualInterface.destroy();
	glUseProgram(0);
	particleModule.shutdown();
	skinnedRenderer.destroy();
	animators.clear();
	shadows.destroy();
	if (program) glDeleteProgram(program);
	libModel.destroy();
	libMesh.destroy();
	textures.destroy();
}

void simulationData::clearLastFrame(GLFWwindow* window, SystemInfo& sysInfo) {
	sysInfo.getCurrentState(window);
	m_framebufferWidth = sysInfo.getWidht();
	m_framebufferHeight = sysInfo.getHeight();
	glViewport(0, 0, sysInfo.getWidht(), sysInfo.getHeight());   // la ventana se puede redimensionar
	glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void simulationData::updateFrame(GLFWwindow* window) {
	visualInterface.endFrame();
	glfwSwapBuffers(window);
	keysInput.clearPressedKeys();   // las pulsaciones solo valen el frame en que llegan
	glfwPollEvents();
}

const bm::anim::Animator& simulationData::poseFor(const Entidad& entity, const SkinnedModel& model) {
	if (entity.characterId == 0) return model.bindPose;

	auto it = animators.find(entity.characterId);
	if (it == animators.end() || it->second.model != entity.model) {
		it = animators.insert_or_assign(entity.characterId,
			ReplayAnimator{ entity.model, bm::anim::Animator(model.skeleton) }).first;
	}
	auto& state = it->second;

	auto clip = model.findClip(entity.animation);
	bool looping = entity.animation == "idle" || entity.animation == "move";
	if (!clip && entity.animation != "death") {
		clip = model.findClip("idle");
		looping = true;
	}
	const double seconds = double(framesInfo.frame - entity.animationStartFrame) / framesInfo.ticksPerSecond;
	if (state.clip != clip.get() || state.looping != looping) {
		state.animator.play(clip, looping, seconds);
		state.clip = clip.get();
		state.looping = looping;
	} else if (clip && seconds != state.seconds) {
		state.animator.setTime(seconds);
	}
	state.seconds = seconds;
	return state.animator;
}

void simulationData::submitEntities(const std::vector<Entidad>& entities) {
	for (const Entidad& entity : entities) {
		const Model& model = libModel.get(entity.model);
		if (model.skinned) {
			float dissolve = 0.0f;
			if (hasDeathAsh && entity.characterId != 0 && entity.animation == "death") {
				if (const auto clip = model.skinned->findClip("death")) {
					const double seconds = double(framesInfo.frame - entity.animationStartFrame) / framesInfo.ticksPerSecond;
					dissolve = bm::anim::deathDissolveProgress(seconds, clip->durationSeconds());
				}
			}
			if (dissolve < 1.0f)
				submitEntidad(skinnedRenderer, *model.skinned, entity, poseFor(entity, *model.skinned), dissolve);
		} else
			submitEntidad(renderer, model, entity);
	}
}

void simulationData::updateCamera(const SystemInfo& sysInfo) {
	const bool isRecording = cameraPathMode == CameraPathMode::Recording;
	const bool isControllingCamera = interactionMode == InteractionMode::ControllingCamera;
	viewCamera.update(keysInput, sysInfo, isRecording && isControllingCamera);
	sceneCameras[freeCameraView].freePose = viewCamera.getPose();
	if (isRecording) saveShotIfRequested();
}

void simulationData::saveShotIfRequested() {
	const bool hasPressedSave = keysInput.wasKeyPressed(GLFW_KEY_SPACE);
	const bool isTypingInPanel = visualInterface.isUsingKeyboard();   // p. ej. escribiendo el frame exacto
	if (!hasPressedSave || isTypingInPanel) return;

	const SceneCamera& selectedCamera = sceneCameras[selectedViewIndex];
	cameraPath.saveShot(framesInfo.frame, selectedCamera);
	std::cout << "Plano guardado en el frame " << framesInfo.frame << ": " << sceneCameraTypeName(selectedCamera.type)
		<< " (" << cameraPath.getShots().size() << " planos)\n";
}

void simulationData::procesMainBodyLoopRealTime(GLFWwindow* window, SystemInfo& sysInfo) {
	clearLastFrame(window, sysInfo);

	// UI
	const bool arePanelsVisible = (interactionMode == InteractionMode::Editing);
	visualInterface.beginFrame(arePanelsVisible);

	// System
	visualInterface.setMouseEnabled(arePanelsVisible);
	updateViewSelection(window, currentViews(sysInfo), sysInfo.getHeight());   // clic selecciona; doble clic en una libre la controla
	updateInteractionMode(window);

	// Camara
	updateCamera(sysInfo);

	submitEntities(map.entities);

	submitEntities(framesInfo.combat[framesInfo.frame]);

	// Light
	const double replaySeconds = static_cast<double>(framesInfo.frame) / framesInfo.ticksPerSecond;
	renderer.submitLights(lights, static_cast<float>(replaySeconds));

	const std::vector<Entidad>& frameEntities = framesInfo.combat[framesInfo.frame];
	iceLanceVfx.submitFrame(renderer, framesInfo.combat, framesInfo.impacts, framesInfo.frame,
		mainCameraView(frameEntities).view, replaySeconds, hasFireBallRelease);   // el vertex shader orienta los billboards por cada camara

	// Las sombras no dependen de la camara: una vez por frame, aunque haya varias vistas
	shadows.render(renderer.getLights(), [&](int lightIndex, GLint alphaMaskLocation) {
		renderer.drawShadowGeometry(libMesh, libMaterial, lightIndex, alphaMaskLocation);
	}, &skinnedRenderer);
	prepareLightingPrograms();
	particleModule.seek(framesInfo.frame);   // el tick fija el estado de las particulas, incluso en pausa; se pintan en cada vista

	// Pintar simulacion
	const std::vector<SceneViewport> views = currentViews(sysInfo);   // otra vez: el doble clic puede haber cambiado el modo
	drawSceneViews(views);

	renderer.clearFrame();
	skinnedRenderer.clear();

	// Pintar la UI
	if (arePanelsVisible) {
		const bool canExport = (cameraPathMode == CameraPathMode::Playback) && !cameraPath.getShots().empty();
		handleCombatPanelAction(drawCombatPanel(framesInfo, canExport));
		const CameraPathPanelAction requestedAction = drawCameraPathPanel(cameraPathMode, cameraPath, sceneCameras[selectedViewIndex], framesInfo, sceneMosaic, characterIds);
		handleCameraPathPanelAction(requestedAction);
		if (cameraPathMode == CameraPathMode::Recording) {
			drawViewHeaders(sceneCameras, views, selectedViewIndex, sysInfo.getHeight());
			drawSelectedCameraPanel(sceneCameras[selectedViewIndex], selectedViewIndex, characterIds);
		}
	}
	else visualInterface.drawCameraModeHint();

	// Mostrar el resultado
	updateFrame(window);
}
void simulationData::updateInteractionMode(GLFWwindow* window) {
	const bool isControllingCamera = interactionMode == InteractionMode::ControllingCamera;
	const bool hasPressedEscape = keysInput.wasKeyPressed(GLFW_KEY_ESCAPE);
	const bool hasLostFocus = !glfwGetWindowAttrib(window, GLFW_FOCUSED);   // Alt+Tab: no volver con el cursor bloqueado
	if (isControllingCamera && (hasPressedEscape || hasLostFocus)) {
		interactionMode = InteractionMode::Editing;
		keysInput.releaseCursor(window);
	}
}

void simulationData::prepareLightingPrograms() {
	if (!skinnedRenderer.empty()) {
		const GLuint skinnedProgram = skinnedRenderer.lightingProgram();
		shadows.bindForLighting(skinnedProgram);
		renderer.applyLights(skinnedProgram);
	}
	shadows.bindForLighting(program);
}

void simulationData::drawSceneInViewport(const SceneViewport& viewport, const CameraView& cameraView) {
	if (!viewport.isVisible()) return;   // ventana minimizada, o los paneles ocupan todo

	glViewport(viewport.x, viewport.y, viewport.width, viewport.height);
	const glm::mat4 projection = glm::perspective(glm::radians(cameraView.fieldOfViewDegrees),
		viewport.aspectRatio(), VIEW_NEAR_PLANE, VIEW_FAR_PLANE);
	const glm::mat4 viewProjection = projection * cameraView.view;

	const glm::mat3 invViewRot = glm::transpose(glm::mat3(cameraView.view));
	const glm::vec3 cameraRight = glm::normalize(invViewRot[0]);
	const glm::vec3 cameraUp    = glm::normalize(invViewRot[1]);
	const glm::vec3 cameraPosition = -(invViewRot * glm::vec3(cameraView.view[3]));
	renderer.drawLighting(libMesh, libMaterial, viewProjection, cameraPosition, cameraRight, cameraUp);
	skinnedRenderer.drawLighting(viewProjection, libMaterial, cameraPosition);
	particleModule.render(cameraView.view, projection);
}
 
std::vector<SceneViewport> simulationData::currentViews(const SystemInfo& sysInfo) const {
	const bool isFullScreen = interactionMode == InteractionMode::ControllingCamera;
	if (isFullScreen) return { SceneViewport{ 0, 0, sysInfo.getWidht(), sysInfo.getHeight() } };

	const SceneViewport sceneArea = visualInterface.getCentralArea(sysInfo.getWidht(), sysInfo.getHeight());
	const bool isPlayingBack = cameraPathMode == CameraPathMode::Playback;
	if (isPlayingBack) return { sceneArea };   // Resultado: una sola camara, la del plano de este frame
	return sceneMosaic.splitArea(sceneArea);
}

void simulationData::updateViewSelection(GLFWwindow* window, const std::vector<SceneViewport>& views, int framebufferHeight) {
	selectedViewIndex = (std::min)(selectedViewIndex, sceneMosaic.getViewCount() - 1);   // si se quitan vistas, la seleccionada puede desaparecer
	const bool isEditing = interactionMode == InteractionMode::Editing;
	if (!isEditing || !visualInterface.wasSceneClicked()) return;
	const bool isPlayingBack = cameraPathMode == CameraPathMode::Playback;
	if (isPlayingBack) {   // en Resultado no hay vistas que elegir: el doble clic solo pone la imagen a pantalla entera
		if (visualInterface.wasSceneDoubleClicked()) enterFullScreen(window);
		return;
	}
	const int clickedView = visualInterface.findViewUnderMouse(views, framebufferHeight);
	if (clickedView == NO_VIEW) return;

	selectedViewIndex = clickedView;
	const bool isFreeCamera = sceneCameras[clickedView].type == SceneCameraType::Free;
	if (isFreeCamera && visualInterface.wasSceneDoubleClicked()) startControllingCamera(window, clickedView);
}

void simulationData::enterFullScreen(GLFWwindow* window) {
	interactionMode = InteractionMode::ControllingCamera;
	keysInput.captureCursor(window);
}

void simulationData::startControllingCamera(GLFWwindow* window, int viewIndex) {
	freeCameraView = viewIndex;
	viewCamera.setPose(sceneCameras[viewIndex].freePose);   // empieza donde estaba esa vista
	enterFullScreen(window);
} 

std::vector<Entidad> simulationData::entitiesForCameras() const {
	return entitiesSmoothedForCamera(framesInfo.combat, framesInfo.frame, framesInfo.ticksPerSecond);
}

CameraView simulationData::cameraViewForView(int viewIndex, const std::vector<Entidad>& frameEntities) const {
	const bool isPlayingBack = cameraPathMode == CameraPathMode::Playback;
	if (isPlayingBack) return cameraPath.viewAtFrame(framesInfo.frame, frameEntities);   // Resultado: planos y transiciones

	const bool isControllingCamera = interactionMode == InteractionMode::ControllingCamera;
	return cameraViewFor(sceneCameras[isControllingCamera ? freeCameraView : viewIndex], frameEntities);   // a pantalla entera, solo la que se mueve
}

CameraView simulationData::mainCameraView(const std::vector<Entidad>& frameEntities) const {
	return cameraViewForView(selectedViewIndex, frameEntities);   // en Resultado y a pantalla entera ya devuelve la que se ve en grande
}

void simulationData::drawSceneViews(const std::vector<SceneViewport>& views) {
	const std::vector<Entidad> cameraEntities = entitiesForCameras();
	for (int viewIndex = 0; viewIndex < (int)views.size(); ++viewIndex)
		drawSceneInViewport(views[viewIndex], cameraViewForView(viewIndex, cameraEntities));
}

void simulationData::handleCameraPathPanelAction(CameraPathPanelAction action) {
	switch (action) {
	case CameraPathPanelAction::SaveMontage: saveMontageFile(); break;
	case CameraPathPanelAction::LoadMontage: loadMontageFile(); break;
	case CameraPathPanelAction::None:        break;
	}
}

void simulationData::saveMontageFile() const {
	const std::optional<std::filesystem::path> chosenFile = askFileToSave("Guardar montaje", dataPath(DEFAULT_MONTAGE_FILE), MONTAGE_FILE_TYPE);
	if (chosenFile) {
		try {
			saveMontage(*chosenFile, cameraPath.getShots());
			std::cout << "Montaje guardado en " << chosenFile->string() << " (" << cameraPath.getShots().size() << " planos)\n";
		}
		catch (const std::exception& error) {
			std::cout << "No se ha guardado el montaje: " << error.what() << "\n";
		}
	}
}

void simulationData::loadMontageFile() {
	const std::optional<std::filesystem::path> chosenFile = askFileToOpen("Cargar montaje", dataPath(DEFAULT_MONTAGE_FILE), MONTAGE_FILE_TYPE);
	if (chosenFile){ 
		try {
			cameraPath.replaceShots(loadMontage(*chosenFile));   // si falla, salta antes de tocar la lista
			std::cout << "Montaje cargado de " << chosenFile->string() << ": " << cameraPath.getShots().size() << " planos\n";
		}
		catch (const std::exception& error) {
			std::cout << "No se ha cargado el montaje: " << error.what() << "\n";
		}
	}
}

void simulationData::handleCombatPanelAction(CombatPanelAction action) {
	switch (action) {
	case CombatPanelAction::ExportVideo: {
		const std::optional<std::filesystem::path> chosenFile = askFileToSave("Exportar video", dataPath("db/montaje_export.mp4"), FileTypeFilter{ ".mp4", "Video (MP4)" });
		if (!chosenFile) {
			break;
		}

		ExportConfig cfg;
		cfg.outputPath = *chosenFile;
		cfg.fps = 60;
		cfg.audioSampleRate = 48000;
		cfg.audioChannels = 2;

		exportVideoOffline(cfg);
		break;
	}

	case CombatPanelAction::None:
		break;
	}
}

void simulationData::exportVideoOffline(const ExportConfig& cfg) {
	const int savedFrame = framesInfo.frame;
	const CameraPathMode savedMode = cameraPathMode;
	const InteractionMode savedInteraction = interactionMode;
	const bool savedPause = framesInfo.isPaused;
	GLint savedDrawBuffer = 0, savedReadBuffer = 0;
	std::array<GLint, 4> savedViewport{};
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDrawBuffer);
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedReadBuffer);
	glGetIntegerv(GL_VIEWPORT, savedViewport.data());

	cameraPathMode = CameraPathMode::Playback;
	interactionMode = InteractionMode::Editing;
	framesInfo.isPaused = true;

	int outW = m_framebufferWidth & ~1;
	int outH = m_framebufferHeight & ~1;

	GLuint fbo, colorTex, depthRbo;
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);

	glGenTextures(1, &colorTex);
	glBindTexture(GL_TEXTURE_2D, colorTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, outW, outH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

	glGenRenderbuffers(1, &depthRbo);
	glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, outW, outH);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

	auto cleanupAndRestore = [&]() {
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, savedDrawBuffer);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, savedReadBuffer);
		glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
		glDeleteFramebuffers(1, &fbo);
		glDeleteTextures(1, &colorTex);
		glDeleteRenderbuffers(1, &depthRbo);

		framesInfo.frame = savedFrame;
		cameraPathMode = savedMode;
		interactionMode = savedInteraction;
		framesInfo.isPaused = savedPause;
		};

	Mp4Exporter exporter;
	if (!exporter.init(cfg.outputPath.wstring(), outW, outH, cfg.fps, cfg.audioSampleRate, cfg.audioChannels)) {
		std::cerr << "[Export] Fallo al iniciar el MP4\n";
		cleanupAndRestore();
		return;
	}

	AudioMixer mixer;
	if (!mixer.loadConfig(dataPath("db/audio_config.json").string())) {
		std::cerr << "[Export] Fallo al cargar audio_config.json\n";
		exporter.endExporter();
		cleanupAndRestore();
		return;
	}

	const double duration = double(framesInfo.combat.size()) / framesInfo.ticksPerSecond;
	mixer.addMusic({ musicTrack, 0.0, duration, true });

	collectSfxEventsFromReplay(framesInfo, mixer);

	mixer.setListenerFunction([this](double t) {
		const size_t cf = size_t(t * framesInfo.ticksPerSecond);
		const size_t idx = (std::min)(cf, framesInfo.combat.size() - 1);
		const CameraView v = cameraPath.viewAtFrame(int(idx), framesInfo.combat[idx]);
		Listener L;
		L.position = glm::vec3(glm::inverse(v.view)[3]);
		L.forward = -glm::normalize(glm::vec3(v.view[0][2], v.view[1][2], v.view[2][2]));
		return L;
	});

	std::vector<int16_t> audioPcm = mixer.render(duration);

	const size_t totalFrames = framesInfo.combat.size();
	std::vector<uint8_t> pixels(outW * outH * 4);
	const size_t audioChunkSize = 48000;
	size_t audioCursor = 0;

	const std::vector<SceneViewport> views = { SceneViewport{ 0, 0, outW, outH } };

	std::cout << "[Export] Iniciando render offline de " << totalFrames << " frames...\n";

	for (size_t f = 0; f < totalFrames; ++f) {
		framesInfo.frame = static_cast<int>(f);

		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glViewport(0, 0, outW, outH);
		glClearColor(0.1f, 0.2f, 0.4f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		submitEntities(map.entities);
		submitEntities(framesInfo.combat[f]);

		const double replaySeconds = double(f) / framesInfo.ticksPerSecond;
		renderer.submitLights(lights, static_cast<float>(replaySeconds));

		const std::vector<Entidad>& frameEntities = framesInfo.combat[f];
		iceLanceVfx.submitFrame(renderer, framesInfo.combat, framesInfo.impacts, f,
			mainCameraView(frameEntities).view, replaySeconds, hasFireBallRelease);

		shadows.render(renderer.getLights(), [&](int lightIndex, GLint alphaMaskLocation) {
			renderer.drawShadowGeometry(libMesh, libMaterial, lightIndex, alphaMaskLocation);
		}, &skinnedRenderer);
		prepareLightingPrograms();
		particleModule.seek(f);

		for (size_t v = 0; v < views.size(); ++v) {
			drawSceneInViewport(views[v], cameraViewForView(static_cast<int>(v), frameEntities));
		}

		renderer.clearFrame();
		skinnedRenderer.clear();

		glReadPixels(0, 0, outW, outH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		if (!exporter.writeFrame(pixels)) {
			std::cerr << "[Export] Fallo al escribir frame " << f << "\n";
			break;
		}

		size_t targetSamples = size_t(replaySeconds * cfg.audioSampleRate);
		while (audioCursor < targetSamples && audioCursor < audioPcm.size() / cfg.audioChannels) {
			size_t toWrite = (std::min)(audioChunkSize, (audioPcm.size() / cfg.audioChannels) - audioCursor);
			exporter.writeAudio(audioPcm.data() + audioCursor * cfg.audioChannels, toWrite);
			audioCursor += toWrite;
		}

		if (f % 10 == 0) {
			glfwPollEvents();
		}
	}

	while (audioCursor < audioPcm.size() / cfg.audioChannels) {
		size_t toWrite = (std::min)(audioChunkSize, (audioPcm.size() / cfg.audioChannels) - audioCursor);
		exporter.writeAudio(audioPcm.data() + audioCursor * cfg.audioChannels, toWrite);
		audioCursor += toWrite;
	}

	exporter.endExporter();
	std::cout << "\n[Export] Completado.\n";

	cleanupAndRestore();
}
