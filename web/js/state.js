const State = {
  currentStep: 1,
  combat: { combatType: null, teamSizeA: 1, teamSizeB: 1 },
  teams: { A: [], B: [] },
  mapId: null,
  spawn: { mode: 'auto', positions: {} },
  music: null,
  environment: {
    pollen: false,
    leaves: false,
    fog: 0,
  },
  ai: {
    mode: 'simulate',
    training: null,
    wandEvolution: null,
  },
};

function resetState() {
  State.currentStep = 1;
  State.combat = { combatType: null, teamSizeA: 1, teamSizeB: 1 };
  State.teams  = { A: [], B: [] };
  State.mapId  = null;
  State.spawn  = { mode: 'auto', positions: {} };
  State.music  = null;
  State.environment = { pollen: false, leaves: false, fog: 0 };
  State.ai     = { mode: 'simulate', training: null, wandEvolution: null };
}
