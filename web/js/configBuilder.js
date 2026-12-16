function buildCombatConfig() {
  const playersObj = {};
  let playerCounter = 1;

  const getSpawnPos = (index, total) => {
    const radius = 20;
    const angle = (index / total) * Math.PI * 2;
    return [
      Math.round(Math.cos(angle) * radius),
      1,
      Math.round(Math.sin(angle) * radius)
    ];
  };

  const allChars = [...State.teams.A, ...State.teams.B];

  allChars.forEach((char, index) => {
    const playerKey = `player_${playerCounter}`;

    let pos = getSpawnPos(index, allChars.length);
    if (State.spawn?.mode === 'manual' && State.spawn.positions[`${char.team}${char.idx}`]) {
        pos = State.spawn.positions[`${char.team}${char.idx}`];
    }

    const wandsCalculation = char.wands.map((w, wIdx) => {
      const MANA_MAX_POR_VARITA = 100; 
      const CAST_DELAY_FIJO = 0.15;
      const RECHARGE_FIJO = 0.80;
      const DISPERSION_FIJA = 2.0;

      return {
        nombre: `Varita ${wIdx + 1}`,
        castDelay: CAST_DELAY_FIJO,
        rechargeTime: RECHARGE_FIJO,
        manaMax: MANA_MAX_POR_VARITA,
        manaActual: MANA_MAX_POR_VARITA,
        recargaMana: 15.0,
        capacidad: w.slots,
        dispersion: DISPERSION_FIJA,
        ranuras: [...w.spells],
        indiceActual: 0,
        tiempoEspera: 0
      };
    })
  
    playersObj[playerKey] = {
      position: pos,
      type: char.simType || "fire_mage",
      model: char.model,
      wands: wandsCalculation,
      basicSpell: char.basicSpell || null,
      controller: char.controller || 'fsm',
      aiWands: char.aiWands || false
    };
    if (char.controller === 'rl') {
      playersObj[playerKey].policyFile = char.policyFile;
    }

    playerCounter++;
  });

  const cfg = {
    map: '../db/' + (MAP_FILES[State.mapId] || 'map.json'),
    metadata: {
      combatType: State.combat.combatType,
      music: State.music || null
    },
    players: playersObj,
    environment: {
      pollen: !!State.environment?.pollen,
      leaves: !!State.environment?.leaves,
      fog: clampFog(State.environment?.fog),
    },
    spells: '../db/spells.json',
    spellsZone: '../db/spells_zone.json'
  }

  if (hasTrainingMage()) {
    cfg.training = JSON.parse(JSON.stringify(State.ai.training));
  }

  if (hasAiWandsMage()) {
    cfg.wandEvolution = JSON.parse(JSON.stringify(State.ai.wandEvolution));
  }

  return cfg;
}

function clampFog(v) {
  const n = Number(v);
  if (!Number.isFinite(n)) return 0;
  return Math.max(0, Math.min(100, Math.round(n)));
}

function cleanChar(c) {
  return {
    playerType: c.playerType,
    simType: c.simType,
    model: c.model,
    entity: c.entity,
    controller: c.controller || 'fsm',
    policyFile: c.policyFile || null,
    aiWands: c.aiWands || false,
    wands: c.wands.map(w => ({ slots: w.slots, spells: [...w.spells] })),
    basicSpell: c.basicSpell || null,
  };
}