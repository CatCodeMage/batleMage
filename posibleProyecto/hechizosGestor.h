#pragma once
#include <array>
#include <vector>
#include <memory>
#include <functional>
#include <optional>
#include <utility>
#include <unordered_map>   // NUEVO: faltaba
#include "hechizos.h"
#include "efectosHechizo.h"

enum class EventoProyectil { Lanzamiento, Expiracion, Destruccion, ImpactoSuperficie, Rebote, FinCombate };
enum class EventoZona { Creacion, Actualizacion, Fin };

struct ContactoProyectil {
    glm::vec3 posicion;
    glm::vec3 normal;
    glm::vec3 direccionEntrante;
};

struct hechizosTemplate {
    SpellDefinitionComponent definition;
    float speed;
    float radius;
    glm::vec3 scale;
    float defaultLifeTime;
    DatosZona zona;   // fijo (JSON): no viaja con cada hechizo en vuelo
};

// en vez de crear y destruir hechizos todo el rato, creamos una piscina con una cantindad poolSize
// con esto cogemos un hechizo plantilla que hay dentro le metemos los valores del hechizo que haya en catalogo
// lo usan y una vez que acaba hacemos reset del hechizo y vuelve a la pool
// con esto hace que no tengamos que pedir memoria constantemente y haya menos fragmentación
class HechizosGestor {
public:
    // Constructor: Pre-crea un número de hechizos en memoria (Pool)
    // 'ids' es del simulador: el gestor solo lo usa para dar id a lo que crea
    HechizosGestor(size_t poolSize, GeneradorIds& ids);

    // Notificaciones sincronas y de solo lectura. Las referencias valen durante la llamada.
    // El contacto solo acompana a ImpactoSuperficie y Rebote.
    using ObservadorProyectil = std::function<void(EventoProyectil, const Hechizo&, const ContactoProyectil*)>;
    using ObservadorZona = std::function<void(EventoZona, const EfectoZona&)>;
    using ObservadorDisparo = std::function<void(EntityId, const SpellDefinitionComponent&)>;
    void setObservadorProyectiles(ObservadorProyectil observador) { observarProyectil = std::move(observador); }
    void setObservadorZonas(ObservadorZona observador) { observarZona = std::move(observador); }
    // Un aviso por disparo, con la primera carta que ha salido en el grupo.
    void setObservadorDisparos(ObservadorDisparo observador) { observarDisparo = std::move(observador); }

    // para registrar los datos del un hechizo 
    void registrarHechizo(
        int id, const std::string& name, ElementType element,
        float cost, float damage, float cooldown,
        float speed, float radius, glm::vec3 scale,
        float maxLifeTime,
        MovementPattern pattern = MovementPattern::Linear,
        CastType castType = CastType::Projectile,
        const DatosZona& zona = {},
        float gravityMultiplier = 0.0f
    );

    // NUEVO: registrar cartas que no vienen de spells.json
    void registrarModificador(int id, const std::string& nombre, float mana, float castDelay,
        const ModificadoresDisparo& mods);
    void registrarMulticast(int id, const std::string& nombre, float mana, float castDelay, int robos);
    void registrarReinicio(int id, const std::string& nombre, float mana, float castDelay);

    // NUEVO: devuelve la carta o nullptr si no existe
    const Carta* getCarta(int id) const;

    // CAMBIO: lanza un hechizo sin modificadores (compatibilidad). Devuelve si ha salido.
    bool spawnSpell(int spellId, const glm::vec3& initialPosition, const glm::vec3& direction,
        int idLanzador = -1);

    // NUEVO: lanza todos los proyectiles de un disparo aplicando sus modificadores.
    // De momento siempre se puede lanzar. Devuelve cuántos han salido.
    int spawnDisparo(const EstadoDisparo& disparo, const glm::vec3& origen, const glm::vec3& direccion,
        int idLanzador);

    // Actualiza todos los hechizos activos (llama al update de cada uno)
    void update(float deltaTime);

    // Homing: quien lleve la simulación indica al principio de cada tick dónde están los
    // posibles objetivos (magos vivos). limpiarObjetivos() y luego setPosicionObjetivo() por cada uno.
    void limpiarObjetivos() { numObjetivos = 0; }
    void setPosicionObjetivo(int id, const glm::vec3& posicion);

    // Método destruya/desactive un hechizo específico
    void destroySpell(Hechizo* spell);

    // NUEVO: colisiones avisa de que un hechizo ha chocado con el mundo (suelo, pared, roca...).
    // El hechizo decide si rebota o desaparece; si desaparece, vuelve al pool.
    void procesarChoqueSuperficie(Hechizo* spell, const glm::vec3& normal, float penetracion,
        std::optional<glm::vec3> puntoImpacto = std::nullopt);

    // Colisiones avisa de que un hechizo ha chocado con una zona que refleja (escudo).
    // Rebota siempre y pasa a ser de idDuenoEscudo. No vuelve al pool.
    void procesarReflejo(Hechizo* spell, const glm::vec3& normal, float penetracion, int idDuenoEscudo);

    // Obtener la lista de hechizos activos
    const std::vector<std::unique_ptr<Hechizo>>& getActiveHechizos() const;

    // Obtener catalogo de hechizos
    const std::unordered_map<int, hechizosTemplate>& getCatalogoHechizos() const;

    // Id de una carta (hechizo, modificador o multicast) por su nombre, o -1 si no existe
    int idPorNombre(const std::string & nombre) const;

    // Zonas activas: el gestor avanza 'tiempo' y las borra; colisiones marca golpes (no es const)
    std::vector<EfectoZona>& getEfectosZona() { return efectosZona; }
    const std::vector<EfectoZona>& getEfectosZona() const { return efectosZona; }
    // Efectos sobre el lanzador de este tick: combate los aplica y llama a limpiar
    const std::vector<EfectoSobreLanzador>& getEfectosSobreLanzador() const { return efectosSobreLanzador; }
    void limpiarEfectosSobreLanzador() { efectosSobreLanzador.clear(); }

    void emptySpells();

private:
    // NUEVO
    Hechizo* sacarDelPool();
    void devolverAlPool(Hechizo* spell, EventoProyectil evento, const ContactoProyectil* contacto = nullptr);
    bool perteneceAlPool(const Hechizo* spell) const;
    void crearZona(const DatosZona& datos, const glm::vec3& posicion, const glm::vec3& direccion,
        const CargaEfecto& carga, int idLanzador);
    void crearZonaAlTerminar(const Hechizo* spell, const glm::vec3& posicion);
    void envejecerZonas(float deltaTime);

    // Homing: posibles objetivos de este tick (array fijo, sin heap)
    struct ObjetivoHoming { int id; glm::vec3 posicion; };
    static constexpr int MAX_OBJETIVOS = 8;
    std::array<ObjetivoHoming, MAX_OBJETIVOS> objetivos{};
    int numObjetivos = 0;
    const ObjetivoHoming* buscarObjetivo(int id) const;
    int elegirObjetivo(const glm::vec3& origen, const glm::vec3& direccion, int idLanzador) const;

    std::vector<std::unique_ptr<Hechizo>> spellPool;

    // NUEVO: índices libres del pool (sacar/devolver es instantáneo)
    std::vector<int> libres;

    std::unordered_map<int, hechizosTemplate> hechizhosCatalog;

    // NUEVO: todas las cartas (proyectiles, modificadores, multicast). Se crean solo al cargar.
    std::unordered_map<int, std::unique_ptr<Carta>> cartas;

    // Zonas y efectos sobre el lanzador pendientes de aplicar por colisiones/combate
    std::vector<EfectoZona> efectosZona;
    std::vector<EfectoSobreLanzador> efectosSobreLanzador;
    GeneradorIds& m_ids;   // NO es suyo: pertenece al simulador
    ZonaId siguienteZona = 1;
    ObservadorProyectil observarProyectil;
    ObservadorZona observarZona;
    ObservadorDisparo observarDisparo;
};
