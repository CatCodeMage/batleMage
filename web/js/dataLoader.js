const Data = {
  players: null,
  characters: null,
  spells: null,
  spellsZone: null,
  cards: null,
  map: null,
  audioConfig: null,
  wands: null,
  maps: null,
};

// Escenarios que se pueden elegir: nombre en la web -> fichero en db/. El primero es el predeterminado
const MAP_FILES = {
  'Arena original': 'map.json',
  'Bosque': 'map_nature.json',
};

async function fetchJson(url) {
  const res = await fetch(url);
  if (!res.ok) {
    throw new Error(`No s'ha pogut carregar ${url} (Status: ${res.status})`);
  }
  return res.json();
}

async function loadAllData() {
  const files = {
    players: '/data/players.json',
    characters: '/data/characters.json',
    spells: '/data/spells.json',
    spellsZone: '/data/spells_zone.json',
    cards: '/data/cards.json',
    map: '/data/map.json',
    audioConfig: '/data/audio_config.json',
  };    

  try {
    const entries = await Promise.all(
      Object.entries(files).map(async ([key, url]) => [key, await fetchJson(url)])
    );

    for (const [key, val] of entries) {
      Data[key] = val;
    }

    Data.maps = {};
    for (const [mapName, fileName] of Object.entries(MAP_FILES)) {
      Data.maps[mapName] = await fetchJson(`/data/${fileName}`);
    }

    return Data;

  } catch (error) {
    alert("Error carregant les dades. Assegura't que server.py està funcionant i que la carpeta db/ existeix.");
    throw error;
  }
}