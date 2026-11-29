const Data = {
  players: null,
  characters: null,
  spells: null,
  cards: null,
  map: null,
  entities: null,
  assets: null,
  hitbox: null,
  wands: null,
};

async function loadAllData() {
  const files = {
    players:  '/data/players.json',
    characters: '/data/characters.json',
    spells:   '/data/spells.json',
    cards:    '/data/cards.json',
    map:      '/data/map.json',
    hitbox:   '/data/hitbox.json',
  };    

  try {
    const entries = await Promise.all(
      Object.entries(files).map(async ([key, url]) => {
        const res = await fetch(url);

        if (!res.ok) {
          throw new Error(`No s'ha pogut carregar ${url} (Status: ${res.status})`);
        }

        return [key, await res.json()];
      })
    );

    for (const [key, val] of entries) {
      Data[key] = val;
    }

    console.log("Dades carregades correctament des de /data/");
    return Data;

  } catch (error) {
    console.error("Error carregant les dades:", error);
    alert("Error carregant les dades. Assegura't que server.py està funcionant i que la carpeta db/ existeix.");
    throw error;
  }
}