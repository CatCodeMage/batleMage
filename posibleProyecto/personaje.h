#pragma once 

#include "controladorPersonaje.h"
#include <memory>
#include <functional>
#include <utility>
#include <vector>
#include "hechizosGestor.h"     // HechizosGestor*: el personaje crea sus propios hechizos
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include "varita.h"
#include "GeneradorIds.h"
#include "CombatTypes.h"
using json = nlohmann::json;

// CombatSimulation aun usa Vector3; se quita al adaptarla a este Personaje
using Vector3 = glm::vec3;

enum class EstadoPersonaje {
    IDLE,      //en la esfera esta siempre en idle
    VOLANDO,    
    CASTEANDO, 
    MUERTO,
    QUEMADO,
    CONGELADO,
    MOJADO,
    ENVENENADO,
};

struct DatosRenderPersonaje
{
    int idPersonaje;
    glm::vec3 m_posicion;
    glm::vec3 m_rotacion;
    float m_radio;
    std::vector<EstadoPersonaje> m_estadosActuales;
};

class Personaje
{
public:
    using ObservadorVida = std::function<void(const Personaje&, float vidaAnterior, EntityId fuente, RitmoDanio ritmo)>;

private:
    std::string m_tipoPersonaje;
    std::string m_model;
    glm::vec3 m_escala;
    int m_id;
    float m_vida;
    float m_vidaMax;
    float m_mana;
    float m_manaMax; 
    float m_capacidadMagia; 
    float m_tiempoQuemado;
    float m_tiempoCongelado;
    int   m_golpesHielo;               // golpes de hielo acumulados (al llegar a GOLPES_PARA_CONGELAR, congela)
    float m_tiempoDesdeUltimoHielo;    // si pasa OLVIDO_HIELO sin hielo, se pierde la acumulación
    float m_danoQuemadura;
    float m_tiempoMojado;
    float m_tiempoEnvenenado;
    float m_danoVeneno;          // daño de cada golpe de veneno
    float m_acumuladorVeneno;    // tiempo desde el último golpe de veneno
    float m_tiempoCasteando;
    glm::vec3 m_posicion;
    glm::vec3 m_rotacion;
    glm::vec3 m_direccion;
    float m_radio;
    float m_margenCasteo;
    std::vector<EstadoPersonaje> m_estadosActuales;
    ControladorPersonaje* m_controlador;
    HechizosGestor* m_gestorHechizos;
    static constexpr int MAX_VARITAS = 4;
    static constexpr float INTERVALO_VENENO = 1.0f;   // segundos entre golpes de veneno
    static constexpr int   GOLPES_PARA_CONGELAR = 4;  // golpes de hielo seguidos necesarios para congelar
    static constexpr float OLVIDO_HIELO = 3.0f;       // segundos sin hielo tras los que se pierde la acumulación
    std::vector<Varita> m_varitas;
    int m_varitaActual;
    ObservadorVida m_observarVida;
    void notificarVida(float vidaAnterior, EntityId fuente, RitmoDanio ritmo = RitmoDanio::Directo) const;
    bool m_mostrarMensajes = true;   // en modo rapido, miles de combates no llenan la consola

public:
    Personaje(int id, glm::vec3 posicionInicial, float radio, HechizosGestor* gestorHechizos, const std::vector<Varita>& varitasIniciales = {});
    void update(float deltaTime);

    void moverse(const glm::vec3& desplazamiento);
    void rotar(const glm::vec3& deltaRotacion);
    void lanzarHechizo();
    void lanzarHechizo(int idHechizo);
    void recibirDano(float cantidadDano, EntityId fuente = INVALID_ENTITY, RitmoDanio ritmo = RitmoDanio::Directo);
    void aumentarVida(float cantidad, EntityId fuente = INVALID_ENTITY);
    void setObservadorVida(ObservadorVida observador) { m_observarVida = std::move(observador); }
    void disminuirMana(float cantidad);
    void aumentarMana(float cantidad);

    void anadirEstado(EstadoPersonaje nuevoEstado, float duracion = 3.0f);
    void borrarEstado(EstadoPersonaje estado);
    bool yaTieneEstado(EstadoPersonaje estado) const;
    std::vector<EstadoPersonaje> getEstados() const;
    void aplicarEfecto(EffectType efecto, float valor, float duracion);


    int getId() const;
    float getVida() const;
    float getMana() const;
    float getRadio() const;
    glm::vec3 getPosicion() const;
    glm::vec3 getRotacion() const;
    glm::vec3 getDireccion() const;
    const char* getModel() const;
    void setPosicion(const glm::vec3& nuevaPosicion);
    void setRotacion(const glm::vec3& nuevaRotacion);
    void setDireccion(const glm::vec3& nuevaDireccion);
    void setRadio(float radio);
    void setControlador(ControladorPersonaje* nuevoControlador);
    void anadirVarita(const Varita& varita);
    void cambiarVarita(int indice);
    Varita* getVaritaActual();
    const std::vector<Varita>& getVaritas() const {return m_varitas;}
    bool dispararVaritaActual();
    const char* getPlayerType() const;
    void setModel(const std::string& m);


    void setGestorHechizos(HechizosGestor* gestor);
    HechizosGestor* getGestorHechizos() const;
    std::string getEstadoPrincipalString() const;

    DatosRenderPersonaje obtenerDatosParaGraficar();

    bool cargarDesdeJson(const std::string& rutaArchivoPlayers, const std::string& tipoPersonaje);

    json exportarCabeceraJson() const; 
    json exportarFrameJson() const;
    void setMostrarMensajes(bool mostrar) { m_mostrarMensajes = mostrar; }
    bool getMostrarMensajes() const { return m_mostrarMensajes; }

    float getVidaMax() const { return m_vidaMax; }
    int getIndiceVaritaActual() const { return m_varitaActual; }   // -1 si no tiene varitas
};
