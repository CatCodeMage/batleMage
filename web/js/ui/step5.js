function renderStep5() {
  const root = document.getElementById('step-5');
  State.ai = State.ai || {};
  State.ai.training = State.ai.training || getDefaultTraining();
  State.ai.wandEvolution = State.ai.wandEvolution || getDefaultWandEvolution();

  root.innerHTML = `
    <h2>Configuración de IA</h2>
    <p class="step-hint">
      Cada mago tiene su controlador. Con algún mago en <strong>train</strong> se entrena una red nueva;
      con <strong>Dejar que la IA configure las varitas</strong> (paso 3) se evolucionan sus varitas.
      Las dos cosas solo funcionan con combate 1v1.
    </p>

    <h3>Controladores por personaje</h3>
    <div id="ai-controllers"></div>

    <div id="ai-training-block" style="display:none"></div>
    <div id="ai-wand-evolution-block" style="display:none"></div>
  `;

  renderAiControllers();
  renderAiTrainingBlock();
  renderAiWandEvolutionBlock();
}

function allCharacters() {
  return [...State.teams.A, ...State.teams.B];
}

function hasTrainingMage() {
  return allCharacters().some(c => c.controller === 'train');
}

function hasAiWandsMage() {
  return allCharacters().some(c => c.aiWands);
}

function getDefaultTraining() {
  return {
    outputName: 'rl_final',
    updates: 1500,
    episodesPerBatch: 96,
    learningRate: 0.0003,
    entropyWeight: 0.01,
    discount: 0.999,
    hiddenLayers: [128, 128],
    episodeSeconds: 600,
    decisionIntervalSeconds: 0.5,
    rewards: {
      damageDealt: 1.0,
      damageReceived: 1.0,
      win: 2.0,
      loss: 1.0,
      timePenaltyPerSecond: 0.001,
    },
    seed: 21,
  };
}

function getDefaultWandEvolution() {
  return {
    policyFile: 'models/battle_mage_rl.bin',
    outputName: 'wands_final',
    generations: 30,
    populationSize: 32,
    episodesPerWand: 128,
    seed: 9,
  };
}

function renderAiControllers() {
  const cont = document.getElementById('ai-controllers');
  const allChars = [
    ...State.teams.A.map((c, i) => ({ ...c, team: 'A', idx: i })),
    ...State.teams.B.map((c, i) => ({ ...c, team: 'B', idx: i })),
  ];

  if (allChars.length === 0) {
    cont.innerHTML = '<em>Primero asigna personajes en el paso 2.</em>';
    return;
  }

  cont.innerHTML = allChars.map(c => {
    const key = `${c.team}${c.idx}`;
    return `
      <div class="ai-char-row" data-key="${key}" data-team="${c.team}" data-idx="${c.idx}">
        <strong>${c.playerType} (${c.team})</strong>
        <label>Controlador:
          <select class="ai-controller-select">
            <option value="fsm"   ${c.controller !== 'rl' && c.controller !== 'train' ? 'selected' : ''}>fsm (máquina de estados)</option>
            <option value="rl"    ${c.controller === 'rl' ? 'selected' : ''}>rl (red ya entrenada)</option>
            <option value="train" ${c.controller === 'train' ? 'selected' : ''}>train (entrenar una red nueva)</option>
          </select>
        </label>
        <label class="ai-policy-label" style="display:${c.controller === 'rl' ? '' : 'none'}">
          Red a cargar (.bin):
          <input type="text" class="ai-policy-input"
                 value="${c.policyFile || ''}"
                 placeholder="models/battle_mage_rl.bin" />
          <button type="button" class="btn-secondary ai-policy-browse">Buscar…</button>
        </label>
      </div>
    `;
  }).join('');

  cont.querySelectorAll('.ai-char-row').forEach(row => {
    const team = row.dataset.team;
    const idx = Number(row.dataset.idx);
    const ch = State.teams[team][idx];

    const sel = row.querySelector('.ai-controller-select');
    const pol = row.querySelector('.ai-policy-label');
    const inp = row.querySelector('.ai-policy-input');

    sel.addEventListener('change', (e) => {
      ch.controller = e.target.value;
      renderStep5();
    });
    inp.addEventListener('input', (e) => {
      ch.policyFile = e.target.value.trim() || null;
    });
    row.querySelector('.ai-policy-browse').addEventListener('click', async () => {
      const chosenPath = await pickModelWithWindowsExplorer();
      if (!chosenPath) return;
      ch.policyFile = chosenPath;
      inp.value = chosenPath;
    });
  });
}

// El navegador no da la ruta completa de un fichero: el explorador lo abre server.py
async function pickModelWithWindowsExplorer() {
  try {
    const res = await fetch('/pick-model');
    const answer = await res.json();
    return answer.path;
  } catch (err) {
    alert('No se pudo abrir el explorador: ' + err.message);
    return null;
  }
}

function renderAiTrainingBlock() {
  const cont = document.getElementById('ai-training-block');
  if (!hasTrainingMage()) { cont.style.display = 'none'; return; }
  cont.style.display = '';

  const t = State.ai.training;
  cont.innerHTML = `
    <h3>Parámetros de entrenamiento</h3>
    <div class="ai-grid">
      <label>outputName (se guarda en models/outputName/current.bin) <input id="t-outputName" type="text" value="${t.outputName}" /></label>
      <label>updates (25–5000, múltiplo 25) <input id="t-updates" type="number" min="25" max="5000" step="25" value="${t.updates}" /></label>
      <label>episodesPerBatch (16–256) <input id="t-episodesPerBatch" type="number" min="16" max="256" value="${t.episodesPerBatch}" /></label>
      <label>learningRate (1e-5–1e-3) <input id="t-learningRate" type="number" min="0.00001" max="0.001" step="0.00001" value="${t.learningRate}" /></label>
      <label>entropyWeight (0–0.1) <input id="t-entropyWeight" type="number" min="0" max="0.1" step="0.001" value="${t.entropyWeight}" /></label>
      <label>discount (0.9–0.999) <input id="t-discount" type="number" min="0.9" max="0.999" step="0.001" value="${t.discount}" /></label>
      <label>episodeSeconds (60–600) <input id="t-episodeSeconds" type="number" min="60" max="600" value="${t.episodeSeconds}" /></label>
      <label>decisionIntervalSeconds (0.1–1.0) <input id="t-decisionIntervalSeconds" type="number" min="0.1" max="1.0" step="0.05" value="${t.decisionIntervalSeconds}" /></label>
      <label>seed (≥0) <input id="t-seed" type="number" min="0" value="${t.seed}" /></label>
    </div>
    <h4>Recompensas</h4>
    <div class="ai-grid">
      <label>damageDealt (0–5) <input id="r-damageDealt" type="number" min="0" max="5" step="0.1" value="${t.rewards.damageDealt}" /></label>
      <label>damageReceived (0–5) <input id="r-damageReceived" type="number" min="0" max="5" step="0.1" value="${t.rewards.damageReceived}" /></label>
      <label>win (0–5) <input id="r-win" type="number" min="0" max="5" step="0.1" value="${t.rewards.win}" /></label>
      <label>loss (0–5) <input id="r-loss" type="number" min="0" max="5" step="0.1" value="${t.rewards.loss}" /></label>
      <label>timePenaltyPerSecond (0–0.01) <input id="r-timePenaltyPerSecond" type="number" min="0" max="0.01" step="0.0001" value="${t.rewards.timePenaltyPerSecond}" /></label>
    </div>
  `;

  const bind = (id, path, cast = Number) => {
    cont.querySelector('#t-' + id)?.addEventListener('input', e => {
      setDeep(State.ai.training, path, cast(e.target.value));
    });
  };
  bind('outputName', 'outputName', String);
  bind('updates', 'updates');
  bind('episodesPerBatch', 'episodesPerBatch');
  bind('learningRate', 'learningRate');
  bind('entropyWeight', 'entropyWeight');
  bind('discount', 'discount');
  bind('episodeSeconds', 'episodeSeconds');
  bind('decisionIntervalSeconds', 'decisionIntervalSeconds');
  bind('seed', 'seed');

  ['damageDealt','damageReceived','win','loss','timePenaltyPerSecond'].forEach(r => {
    cont.querySelector('#r-' + r).addEventListener('input', e => {
      State.ai.training.rewards[r] = Number(e.target.value);
    });
  });
}

function renderAiWandEvolutionBlock() {
  const cont = document.getElementById('ai-wand-evolution-block');
  if (!hasAiWandsMage()) { cont.style.display = 'none'; return; }
  cont.style.display = '';

  const w = State.ai.wandEvolution;
  cont.innerHTML = `
    <h3>Parámetros de evolución de varitas</h3>
    <div class="ai-grid">
      <label>policyFile (red para probar las varitas de los magos fsm) <input id="w-policyFile" type="text" value="${w.policyFile}" /></label>
      <label>outputName <input id="w-outputName" type="text" value="${w.outputName}" /></label>
      <label>generations (1–50) <input id="w-generations" type="number" min="1" max="50" value="${w.generations}" /></label>
      <label>populationSize (8–64) <input id="w-populationSize" type="number" min="8" max="64" value="${w.populationSize}" /></label>
      <label>episodesPerWand (16–256) <input id="w-episodesPerWand" type="number" min="16" max="256" value="${w.episodesPerWand}" /></label>
      <label>seed (≥0) <input id="w-seed" type="number" min="0" value="${w.seed}" /></label>
    </div>
  `;

  const bind = (id, field, cast = Number) => {
    cont.querySelector('#w-' + id).addEventListener('input', e => {
      State.ai.wandEvolution[field] = cast(e.target.value);
    });
  };
  bind('policyFile', 'policyFile', String);
  bind('outputName', 'outputName', String);
  bind('generations', 'generations');
  bind('populationSize', 'populationSize');
  bind('episodesPerWand', 'episodesPerWand');
  bind('seed', 'seed');
}

function setDeep(obj, path, value) {
  const parts = path.split('.');
  let cur = obj;
  for (let i = 0; i < parts.length - 1; i++) cur = cur[parts[i]];
  cur[parts[parts.length - 1]] = value;
}

function validateStep5() {
  const trains = hasTrainingMage();
  const evolvesWands = hasAiWandsMage();
  const is1v1 = State.combat.combatType === '1v1';

  if ((trains || evolvesWands) && !is1v1) {
    alert('Entrenar y evolucionar varitas solo funcionan con combatType "1v1"');
    return false;
  }

  for (const team of ['A', 'B']) {
    for (const c of State.teams[team]) {
      if (c.controller === 'rl' && !c.policyFile) {
        alert(`${c.playerType} (${team}) tiene controller "rl" pero sin policyFile`);
        return false;
      }
    }
  }

  if (trains) {
    const t = State.ai.training;
    if (!/^[a-zA-Z0-9_]+$/.test(t.outputName)) {
      alert('outputName solo admite letras, números y _'); return false;
    }
    if (t.updates < 25 || t.updates > 5000 || t.updates % 25 !== 0) {
      alert('updates debe estar entre 25 y 5000 y ser múltiplo de 25'); return false;
    }
    if (t.episodesPerBatch < 16 || t.episodesPerBatch > 256) {
      alert('episodesPerBatch debe estar entre 16 y 256'); return false;
    }
    if (t.learningRate < 0.00001 || t.learningRate > 0.001) {
      alert('learningRate debe estar entre 0.00001 y 0.001'); return false;
    }
    if (t.entropyWeight < 0 || t.entropyWeight > 0.1) {
      alert('entropyWeight debe estar entre 0 y 0.1'); return false;
    }
    if (t.discount < 0.9 || t.discount > 0.999) {
      alert('discount debe estar entre 0.9 y 0.999'); return false;
    }
    if (t.episodeSeconds < 60 || t.episodeSeconds > 600) {
      alert('episodeSeconds debe estar entre 60 y 600'); return false;
    }
    if (t.decisionIntervalSeconds < 0.1 || t.decisionIntervalSeconds > 1.0) {
      alert('decisionIntervalSeconds debe estar entre 0.1 y 1.0'); return false;
    }
  }

  if (evolvesWands) {
    const w = State.ai.wandEvolution;
    if (!/^[a-zA-Z0-9_]+$/.test(w.outputName)) {
      alert('outputName solo admite letras, números y _'); return false;
    }
    if (w.generations < 1 || w.generations > 50) {
      alert('generations debe estar entre 1 y 50'); return false;
    }
    if (w.populationSize < 8 || w.populationSize > 64) {
      alert('populationSize debe estar entre 8 y 64'); return false;
    }
    if (w.episodesPerWand < 16 || w.episodesPerWand > 256) {
      alert('episodesPerWand debe estar entre 16 y 256'); return false;
    }
  }

  return true;
}