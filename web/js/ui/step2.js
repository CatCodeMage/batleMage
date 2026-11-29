function renderStep2() {
  const root = document.getElementById('step-2');
  const characters = Object.entries(Data.characters || {});

  root.innerHTML = `
    <h2>Asigna personajes a los equipos</h2>
    <div class="teams">
      <div class="team team-a" id="team-a"></div>
      <div class="team team-b" id="team-b"></div>
    </div>
    <h3>Personajes disponibles</h3>
    <div class="player-pool">
      ${characters.map(([name, c]) => `
        <div class="player-card" data-player="${name}" title="tipo: ${c.simType}">
          <strong>${name}</strong>
        </div>
      `).join('')}
    </div>
  `;

  renderTeamSlots('A', State.combat.teamSizeA);
  renderTeamSlots('B', State.combat.teamSizeB);

  root.querySelectorAll('.player-card').forEach(card => {
    card.addEventListener('click', () => {
      assignToFirstEmptySlot(card.dataset.player);
      renderStep2();
    });
  });
}

function renderTeamSlots(team, size) {
  const container = document.getElementById(`team-${team.toLowerCase()}`);
  const assigned = State.teams[team];

  container.innerHTML = `<h3>Equipo ${team}</h3>`;

  for (let i = 0; i < size; i++) {
    const p = assigned[i];

    if (p) {
      const img = Data.characters?.[p.playerType]?.img || '';
      container.innerHTML += `
        <div class="team-card" data-team="${team}" data-idx="${i}">
          ${img ? `<img class="team-card-img" src="${img}" alt="${p.playerType}">` : ''}
          <span class="team-card-name">${p.playerType}</span>
          <button class="btn-remove" data-team="${team}" data-idx="${i}">✕</button>
        </div>`;
    } else {
      container.innerHTML += `
        <div class="team-card empty" data-team="${team}" data-idx="${i}">
          <em>Vacío</em>
        </div>`;
    }
  }

  container.querySelectorAll('.btn-remove').forEach(btn => {
    btn.addEventListener('click', () => {
      State.teams[btn.dataset.team].splice(Number(btn.dataset.idx), 1);
      renderStep2();
    });
  });
}

function assignToFirstEmptySlot(playerName) {
  for (const team of ['A', 'B']) {
    const size = team === 'A' ? State.combat.teamSizeA : State.combat.teamSizeB;
    if (State.teams[team].length < size) {
      const charData = Data.characters?.[playerName] || {};
      const simType = charData.simType || "fire_mage";
      const modelName = charData.model || (team === 'A' ? 'player_red' : 'player_blue');

      State.teams[team].push({
        id: `player_${team}_${State.teams[team].length + 1}`,
        playerType: playerName,
        simType: simType,
        model: modelName,
        entity: team === 'A' ? 'player_red' : 'player_blue',
        wands: [],
        basicSpell: null,
        aiWands: false
      });
      return;
    }
  }
}

function validateStep2() {
  const okA = State.teams.A.length === State.combat.teamSizeA;
  const okB = State.teams.B.length === State.combat.teamSizeB;
  if (!okA || !okB) { alert('Completa todos los slots de ambos equipos'); return false; }
  return true;
}