function renderStep6() {
  const root = document.getElementById('step-6');
  root.innerHTML = `
    <h2>Revisión y lanzamiento</h2>
    <div id="review-summary" class="review-summary"></div>
    <div class="review-actions">
      <button id="btn-simulate" class="btn-primary">Simular</button>
    </div>
    <details class="review-json">
      <summary>Ver JSON generado</summary>
      <pre id="review-json-pre"></pre>
    </details>
  `;

  renderSummary();
  bindActions();
}

function renderSummary() {
  const summary = document.getElementById('review-summary');

  const combatLabels = {
    '1v1': '1 vs 1',
    '2v2': '2 vs 2',
    '1vhorde': '1 vs Horda',
    'hordevshorde': 'Horda vs Horda',
  };

  summary.innerHTML = `
    <div class="summary-block">
      <h3>Modo de combate</h3>
      <p><strong>${combatLabels[State.combat.combatType] || State.combat.combatType}</strong></p>
      <p>Equipo A: ${State.combat.teamSizeA} · Equipo B: ${State.combat.teamSizeB}</p>
    </div>

    <div class="summary-block">
      <h3>Mapa</h3>
      <p><code>${State.mapId}</code></p>
    </div>

    <div class="summary-teams">
      ${renderTeamSummary('A', State.teams.A)}
      ${renderTeamSummary('B', State.teams.B)}
    </div>

    <div class="summary-block">
  
    <h3>Ambiente</h3>
      <p>Polen: <strong>${State.environment.pollen ? 'Sí' : 'No'}</strong></p>
      <p>Hojas: <strong>${State.environment.leaves ? 'Sí' : 'No'}</strong></p>
      <p>Niebla: <strong>${State.environment.fog}</strong> / 100</p>
    </div>
  `;
}

function renderTeamSummary(team, chars) {
  return `
    <div class="summary-team team-${team}">
      <h3 style="color:${team === 'A' ? 'var(--accent)' : 'var(--blue)'}">Equipo ${team}</h3>
      ${chars.length === 0 ? '<em>Vacío</em>' : chars.map((c, i) => {
        const playerName = team === 'A' ? `player_${i + 1}` : `player_${State.teams.A.length + i + 1}`;
        
        return `
          <div class="summary-char">
            <strong>${playerName}</strong> (${c.playerType})
            <ul>
              ${c.aiWands 
                ? '<li><em>Varitas generadas por la IA</em></li>'
                : (c.wands.length === 0 
                    ? '<li><em>Sin varitas</em></li>'
                    : c.wands.map(w => `
                        <li>
                          <span class="wand-name">Varita (${w.slots} esp.)</span>
                          <span class="wand-spells">${w.spells.length > 0 ? w.spells.join(' → ') : 'Vacía'}</span>
                        </li>
                      `).join('')
                  )
              }
              ${c.basicSpell
                ? `<li class="basic-spell"><em>Básico:</em> ${c.basicSpell}</li>`
                : ''}
            </ul>
          </div>
        `;
      }).join('')}
    </div>
  `;
}

function bindActions() {
  document.getElementById('btn-simulate').addEventListener('click', async () => {
    if (!validateAllSteps()) return;
    const cfg = buildCombatConfig(State.ai.mode || 'simulate');
    showJson(cfg);

    try {
      const res = await fetch('/save-combat', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(cfg),
      }); 
      const data = await res.json();

      if (!res.ok || !data.ok) throw new Error(data.error || 'Error desconocido');
      
      alert(`Guardado correctamente en ${data.path}`);
      
    } catch (err) {
      alert('Error al guardar: ' + err.message);
      console.error(err);
    }
  });
}

function showJson(cfg) {
  const pre = document.getElementById('review-json-pre');
  pre.textContent = JSON.stringify(cfg, null, 2);
}

function validateAllSteps() {
  const validators = [
    validateStep1,
    validateStep2,
    validateStep3,
    validateStep4,
  ];
  for (const v of validators) {
    if (!v()) {
      alert('Hay errores en pasos anteriores. Vuelve a revisarlos.');
      return false;
    }
  }
  return true;
}