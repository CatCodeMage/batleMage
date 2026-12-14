function getAvailableMaps() {
  if (Data.maps && typeof Data.maps === 'object') {
    return Object.entries(Data.maps).map(([id, def]) => ({ id, def }));
  }
  return [{ id: 'map_arena_01', def: Data.map }];
}

function renderStep4() {
  const root = document.getElementById('step-4');
  const maps = getAvailableMaps();

  if (!State.mapId || !maps.find(m => m.id === State.mapId)) {
    State.mapId = maps[0].id;
  }

  root.innerHTML = `
    
    <div class="map-grid">
      ${maps.map(m => renderMapCard(m, m.id === State.mapId)).join('')}
    </div>
    <h3>Elige la música ambiente</h3>
    <div id="music-picker" class="music-picker"></div>
    <div id="spawn-options-container"></div>
    <h3>Ambiente</h3>
    <div id="environment-controls" class="environment-controls"></div>
  `;

  root.querySelectorAll('.map-card').forEach(card => {
    card.addEventListener('click', () => {
      State.mapId = card.dataset.mapId;
      renderStep4();
    });
  });

  renderMusicPicker();
  renderSpawnOptions();
  renderEnvironmentControls();
}

function renderMapCard(mapEntry, isSelected) {
  const def = mapEntry.def || {};
  const scale = def.scale || [100, 1, 100];
  const entityCount = def.entities ? Object.keys(def.entities).length : 0;
  const assetName = def.asset || 'desconocido';

  return `
    <div class="map-card ${isSelected ? 'selected' : ''}" data-map-id="${mapEntry.id}">
      <div class="map-thumb" data-asset="${assetName}">
        <span class="map-thumb-label">${assetName}</span>
      </div>
      <h3>${mapEntry.id}</h3>
      <ul class="map-meta">
        <li><strong>Tamaño:</strong> ${scale[0]} × ${scale[2]}</li>
        <li><strong>Entidades:</strong> ${entityCount}</li>
        <li><strong>Suelo:</strong> ${assetName}</li>
      </ul>
    </div>
  `;
}

function renderMusicPicker() {
  const cont = document.getElementById('music-picker');
  const tracks = Data.audioConfig?.assets?.music || [];

  if (tracks.length === 0) {
    cont.innerHTML = '<em>No hay pistas de música en audio_config.json</em>';
    return;
  }

  if (!State.music || !tracks.find(t => t.id === State.music)) {
    State.music = tracks[0].id;
  }

  cont.innerHTML = `<label>
      <strong>Pista:</strong>
      <select id="music-select">
        ${tracks.map(t => `
          <option value="${t.id}" ${State.music === t.id ? 'selected' : ''}>
            ${t.name || t.id}
          </option>
        `).join('')}
      </select>
    </label>
    <audio id="music-preview" controls preload="none"
           style="display:block;margin-top:8px;width:100%"></audio>`;

  const select = cont.querySelector('#music-select');
  const audio = cont.querySelector('#music-preview');

  const updateAudio = (id) => {
    const track = tracks.find(t => t.id === id);
    if (!track) {
      return;
    }

    audio.src = "/" + track.path;
  }

  updateAudio(State.music);

  select.addEventListener('change', (e) => {
    State.music = e.target.value;
    updateAudio(State.music)
  })
}

function renderSpawnOptions() {
  const root = document.getElementById('spawn-options-container');
  if (!root) return;

  const container = document.createElement('div');
  container.className = 'spawn-options';
  container.innerHTML = `
    <h3>Distribución inicial</h3>
    <label>
      <input type="radio" name="spawn-mode" value="auto"
        ${(State.spawn?.mode ?? 'auto') === 'auto' ? 'checked' : ''} />
      Automática (círculo alrededor del centro)
    </label>
    <label>
      <input type="radio" name="spawn-mode" value="manual"
        ${State.spawn?.mode === 'manual' ? 'checked' : ''} />
      Manual (editar coordenadas)
    </label>
    <div id="spawn-manual" class="spawn-manual"></div>
  `;
  root.innerHTML = '';
  root.appendChild(container);

  container.querySelectorAll('input[name=spawn-mode]').forEach(r => {
    r.addEventListener('change', () => {
      State.spawn = State.spawn || {};
      State.spawn.mode = r.value;
      renderStep4();
    });
  });

  if (State.spawn?.mode === 'manual') {
    renderManualSpawnEditor(document.getElementById('spawn-manual'));
  } else if (!State.spawn) {
    State.spawn = { mode: 'auto' };
  }
}

function renderManualSpawnEditor(container) {
  const allChars = [
    ...State.teams.A.map((c, i) => ({ ...c, team: 'A', idx: i })),
    ...State.teams.B.map((c, i) => ({ ...c, team: 'B', idx: i })),
  ];

  State.spawn.positions = State.spawn.positions || {};

  container.innerHTML = allChars.map(c => {
    const key = `${c.team}${c.idx}`;
    const pos = State.spawn.positions[key] || [0, 0, 0];
    return `
      <div class="spawn-row" data-key="${key}">
        <strong>${c.playerType} (${c.team})</strong>
        <label>X <input type="number" step="0.5" data-axis="0" value="${pos[0]}" /></label>
        <label>Y <input type="number" step="0.5" data-axis="1" value="${pos[1]}" /></label>
        <label>Z <input type="number" step="0.5" data-axis="2" value="${pos[2]}" /></label>
      </div>
    `;
  }).join('');

  container.querySelectorAll('.spawn-row').forEach(row => {
    const key = row.dataset.key;
    row.querySelectorAll('input').forEach(input => {
      input.addEventListener('input', () => {
        State.spawn.positions[key] = State.spawn.positions[key] || [0, 0, 0];
        State.spawn.positions[key][Number(input.dataset.axis)] = Number(input.value) || 0;
      });
    });
  });
}

function renderEnvironmentControls() {
  const cont = document.getElementById('environment-controls');
  if (!cont) return;

  State.environment = State.environment || { pollen: false, leaves: false, fog: 0 };
  const env = State.environment;

  const fogValue = (() => {
    const n = Number(env.fog);
    if (!Number.isFinite(n)) return 0;
    return Math.max(0, Math.min(100, Math.round(n)));
  })();

  cont.innerHTML = `
    <label class="env-row">
      <input type="checkbox" id="env-pollen" ${env.pollen ? 'checked' : ''} />
      <span>Polen</span>
    </label>
    <label class="env-row">
      <input type="checkbox" id="env-leaves" ${env.leaves ? 'checked' : ''} />
      <span>Hojas</span>
    </label>
    <div class="env-slider">
      <label for="env-fog"><strong>Niebla:</strong></label>
      <input type="range" id="env-fog" min="0" max="100" step="1" value="${fogValue}" />
      <output id="env-fog-output" for="env-fog">${fogValue} / 100</output>
    </div>
    <div>
      <button type="button" id="env-reset" class="btn-ghost">Restablecer</button>
    </div>
  `;

  const pollenEl = cont.querySelector('#env-pollen');
  const leavesEl = cont.querySelector('#env-leaves');
  const fogEl    = cont.querySelector('#env-fog');
  const fogOut   = cont.querySelector('#env-fog-output');
  const resetBtn = cont.querySelector('#env-reset');

  pollenEl.addEventListener('change', () => {
    State.environment.pollen = pollenEl.checked;
  });

  leavesEl.addEventListener('change', () => {
    State.environment.leaves = leavesEl.checked;
  });

  fogEl.addEventListener('input', () => {
    const v = Math.max(0, Math.min(100, Math.round(Number(fogEl.value) || 0)));
    State.environment.fog = v;
    fogOut.textContent = `${v} / 100`;
  });

  resetBtn.addEventListener('click', () => {
    State.environment = { pollen: false, leaves: false, fog: 0 };
    pollenEl.checked = false;
    leavesEl.checked = false;
    fogEl.value = 0;
    fogOut.textContent = '0 / 100';
  });
}

function validateStep4() {
  if (!State.mapId) {
    alert('Selecciona un mapa');
    return false;
  }
  return true;
}
