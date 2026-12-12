#pragma once

struct FramesData;

enum class CombatPanelAction { None, ExportVideo };

CombatPanelAction drawCombatPanel(FramesData& framesInfo, bool canExport);