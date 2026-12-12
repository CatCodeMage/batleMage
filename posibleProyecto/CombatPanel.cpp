#include "CombatPanel.h"
#include "simulationData.h"
#include <imgui.h>
#include <algorithm>

CombatPanelAction drawCombatPanel(FramesData& framesInfo, bool canExport) {
	CombatPanelAction action = CombatPanelAction::None;
	const int lastFrame = static_cast<int>(framesInfo.combat.size()) - 1;

	ImGui::Begin("Combate");

	ImGui::Checkbox("Pausa", &framesInfo.isPaused);
	ImGui::SliderInt("Frame", &framesInfo.frame, 0, lastFrame);

	ImGui::InputInt("Frame exacto", &framesInfo.frame);
	const bool isTypingFrame = ImGui::IsItemActive();   // tambien cuenta mantener pulsado + o -
	if (isTypingFrame) {
		framesInfo.isPaused = true;       // si no, el combate avanza mientras se escribe
	}
	framesInfo.frame = std::clamp(framesInfo.frame, 0, lastFrame);   // InputInt no tiene limites

	ImGui::Text("%.0f FPS", ImGui::GetIO().Framerate);
	ImGui::Separator();

	// Botón de exportación
	ImGui::BeginDisabled(!canExport);
	if (ImGui::Button("Exportar MP4...", ImVec2(-1.0f, 0.0f))) {
		action = CombatPanelAction::ExportVideo;
	}
	ImGui::EndDisabled();

	if (!canExport && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("Cambia a Resultado y guarda al menos un plano antes de exportar");
	}

	ImGui::End();
	return action;
}