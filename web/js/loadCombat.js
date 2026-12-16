async function loadSavedCombat() {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = '.json,application/json';
    input.addEventListener('change', async () => {
        const file = input.files[0];
        if (!file) return;

        
        try {
            const text = await file.text();
            let cfg;

            try {
                cfg = JSON.parse(text);
            } catch (error) {
                alert(`Error cargando el combate guardado: ${error}`)
            }

            applyConfigToState(cfg);
            renderStep(1);
        } catch (e) {
            alert('Se esperaba um json como el que se genera')
        }
    });

    input.click();
}

function applyConfigToState (cfg) {
    const errors = [];
    if (!cfg || typeof cfg !== 'object') {
        errors.push('el archivo no es un objeto JSON');
    }
    if (cfg && !cfg.metadata) {
        errors.push('falta "metadata"');
    }
    if (cfg && cfg.metadata && !cfg.metadata.combatType) {
        errors.push('falta "metadata.combatType"');
    }
    if (cfg && !cfg.players){
        errors.push('falta "players"');
    }
    if (cfg && cfg.players && Object.keys(cfg.players).length === 0) {
        errors.push('"players" está vacío');
    }

    if (cfg && cfg.players) {
        for (const [key, p] of Object.entries(cfg.players)) {
            if (!p.position || !Array.isArray(p.position) || p.position.length !== 3) {
                errors.push(`${key} no tiene "position" válida [x,y,z]`);
            }
            if (!p.type) {
                errors.push(`${key} no tiene "type" (clave de players.json)`);
            }
        }
    }

    if (errors.length > 0) {
        throw new Error('El archivo no tiene la estructura de un combate válido:\n' + errors.join('\n'));
    }

    const combatType = cfg.metadata.combatType || '1v1';
    const playerKeys = Object.keys(cfg.players).sort((a, b) =>
        parseInt(a.replace('player_', ''), 10) - parseInt(b.replace('player_', ''), 10)
    );

    const total = playerKeys.length;
    const [sizeA, sizeB] = deriveTeamSizes(combatType, total);

    State.combat = { combatType, teamSizeA: sizeA, teamSizeB: sizeB };
    State.teams = { A: [], B: [] };
    State.spawn = { mode: 'auto', positions: {} };
    State.music = cfg.metadata.music || null;
    State.mapId = mapNameFromPath(cfg.map);
    const env = cfg.environment || {};
    State.environment = {
        pollen: env.pollen === true,
        leaves: env.leaves === true,
        fog: clampFog(env.fog ?? 0),
    };
    State.ai = { training: null, wandEvolution: null };

    playerKeys.forEach((key, i) => {
        const p = cfg.players[key];
        const team = i < sizeA ? 'A' : 'B';
        const index = i < sizeA ? i : i - sizeA;

        const playerType = p.playerType || findPlayerTypeByModel(p.model, p.type) || p.type || `Player ${i + 1}`;

        State.teams[team].push({
            id: `player_${team}_${index + 1}`,
            playerType,
            simType: p.type || 'fire_mage',
            model:   p.model || (team === 'A' ? 'player_red' : 'player_blue'),
            entity:  team === 'A' ? 'player_red' : 'player_blue',
            controller: p.controller || 'fsm',
            policyFile: p.policyFile || null,
            aiWands: !!p.aiWands,
            basicSpell: p.basicSpell || null,
            wands: (p.wands || []).map(w => ({
            slots: w.capacidad || (w.ranuras ? w.ranuras.length : 4),
            spells: [...(w.ranuras || [])],
            })),
        });
        
    });

    const positions = playerKeys.map(k => cfg.players[k].position);
    const autoPositions = positions.map((_, i) => {
        const a = (i / total) * Math.PI * 2;
        return [Math.round(Math.cos(a) * 20), 1, Math.round(Math.sin(a) * 20)];
    });
    const isAuto = positions.every((p, i) =>
        p && p[0] === autoPositions[i][0] && p[1] === autoPositions[i][1] && p[2] === autoPositions[i][2]
    );

    if (!isAuto) {
        State.spawn.mode = 'manual';
        playerKeys.forEach((k, i) => {
            const team = i < sizeA ? 'A' : 'B';
            const idx  = i < sizeA ? i : i - sizeA;
            State.spawn.positions[`${team}${idx}`] = cfg.players[k].position;
        });
    }

    if (cfg.training) {
        const base = getDefaultTraining();
        State.ai.training = { ...base, ...cfg.training };
        if (cfg.training?.rewards) {
            State.ai.training.rewards = { ...base.rewards, ...cfg.training.rewards };
        }
    }
    if (cfg.wandEvolution) {
        State.ai.wandEvolution = { ...getDefaultWandEvolution(), ...cfg.wandEvolution };
    }
}

// Combates viejos sin "map" o con una ruta desconocida: null, y el paso 4 marca el predeterminado
function mapNameFromPath(mapPath) {
  const fileName = (mapPath || '').split('/').pop();
  const match = Object.entries(MAP_FILES).find(([, file]) => file === fileName);
  return match ? match[0] : null;
}

function deriveTeamSizes(combatType, total) {
  switch (combatType) {
    case '1v1': 
        return [1, 1];
    case '2v2': 
        return [2, 2];
    case '1vhorde': 
        return [1, total - 1];
    case 'hordevshorde': {
      const half = Math.floor(total / 2);
      return [half, total - half];
    }
    default:
        return [Math.ceil(total / 2), Math.floor(total / 2)];
  }
}

function findPlayerTypeByModel(model, simType) {
    if (!Data.characters) return null;
    if (model) {
        for (const [name, c] of Object.entries(Data.characters)) {
            if (c.model === model) return name;
        }
    }

    if (simType) {
        for (const [name, c] of Object.entries(Data.characters)) {
            if (c.simType === simType) return name;
        }
    }

    return null;
}