#include "personaje.h"
#include <iostream>
#include <fstream>
using namespace std;

Personaje::Personaje(int id, glm::vec3 posicionInicial, float radio, HechizosGestor* gestorHechizos, const std::vector<Varita>& varitasIniciales)
{
    this->m_id = id;
    this->m_posicion = posicionInicial;
    this->m_escala = glm::vec3(1.0f,1.0f,1.0f);
    this->m_rotacion = glm::vec3(0.0f,0.0f,0.0f);
    this->m_direccion = glm::vec3(0.0f, 0.0f, 1.0f);
    this->m_radio = radio;
    this->m_margenCasteo = 0.5f;
    this->m_vidaMax = 100.0f;
    this->m_vida = this->m_vidaMax;
    this->m_manaMax = 50.0f;
    this->m_mana = this->m_manaMax; 
    this->m_tiempoCasteando = 0.0f;
    this->m_tiempoQuemado = 0.0f;
    this->m_tiempoCongelado = 0.0f;
    this->m_golpesHielo = 0;
    this->m_tiempoDesdeUltimoHielo = 0.0f;
    this->m_danoQuemadura = 5.0f;
    this->m_tiempoMojado = 0.0f;
    this->m_tiempoEnvenenado = 0.0f;
    this->m_danoVeneno = 0.0f;
    this->m_acumuladorVeneno = 0.0f;
    anadirEstado(EstadoPersonaje::IDLE);
    m_controlador = nullptr;
    m_gestorHechizos = gestorHechizos;
    m_varitas = varitasIniciales;
    m_varitaActual = m_varitas.empty() ? -1 : 0;
}

void Personaje::anadirEstado(EstadoPersonaje nuevoEstado, float duracion)
{
    if (nuevoEstado == EstadoPersonaje::QUEMADO)
    {
        m_tiempoQuemado = duracion;
    }
    else if (nuevoEstado == EstadoPersonaje::CONGELADO)
    {
        m_tiempoCongelado = duracion;
    }
    else if (nuevoEstado == EstadoPersonaje::MOJADO)
    {
        m_tiempoMojado = duracion;
    }
    else if (nuevoEstado == EstadoPersonaje::ENVENENADO)
    {
        m_tiempoEnvenenado = duracion;
    }
    else if (nuevoEstado == EstadoPersonaje::CASTEANDO)
    {
        m_tiempoCasteando = duracion;
        borrarEstado(EstadoPersonaje::VOLANDO);
    }

    if (!yaTieneEstado(nuevoEstado))
    {
        m_estadosActuales.push_back(nuevoEstado);
    }
}

void Personaje::borrarEstado(EstadoPersonaje estado)
{
    if (estado == EstadoPersonaje::QUEMADO)   m_tiempoQuemado = 0.0f;
    if (estado == EstadoPersonaje::CONGELADO) m_tiempoCongelado = 0.0f;
    if (estado == EstadoPersonaje::MOJADO)    m_tiempoMojado = 0.0f;
    if (estado == EstadoPersonaje::ENVENENADO)
    {
        m_tiempoEnvenenado = 0.0f;
        m_acumuladorVeneno = 0.0f;
    }
    if (estado == EstadoPersonaje::CASTEANDO) m_tiempoCasteando = 0.0f;

    auto it = std::find(m_estadosActuales.begin(), m_estadosActuales.end(), estado);
    if (it != m_estadosActuales.end())
    {
        m_estadosActuales.erase(it);
    }
}

bool Personaje::yaTieneEstado(EstadoPersonaje estado) const
{
    return std::find(m_estadosActuales.begin(), m_estadosActuales.end(), estado) != m_estadosActuales.end();
}

void Personaje::update(float deltaTime)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO)) return;

    // La acumulación de hielo se pierde si pasa un rato sin recibir hielo
    if (m_golpesHielo > 0)
    {
        m_tiempoDesdeUltimoHielo += deltaTime;
        if (m_tiempoDesdeUltimoHielo >= OLVIDO_HIELO) m_golpesHielo = 0;
    }

    if (yaTieneEstado(EstadoPersonaje::QUEMADO))
    {
        recibirDano(m_danoQuemadura * deltaTime, INVALID_ENTITY, RitmoDanio::Periodico);
        m_tiempoQuemado -= deltaTime;

        if (yaTieneEstado(EstadoPersonaje::MUERTO)) return;

        if (m_tiempoQuemado <= 0.0f)
        {
            borrarEstado(EstadoPersonaje::QUEMADO);
        }
    }

    // El veneno hace daño a golpes, cada INTERVALO_VENENO segundos (la quemadura es continua)
    if (yaTieneEstado(EstadoPersonaje::ENVENENADO))
    {
        m_acumuladorVeneno += deltaTime;
        m_tiempoEnvenenado -= deltaTime;
        if (m_acumuladorVeneno >= INTERVALO_VENENO)
        {
            m_acumuladorVeneno -= INTERVALO_VENENO;
            recibirDano(m_danoVeneno, INVALID_ENTITY, RitmoDanio::Periodico);

            if (yaTieneEstado(EstadoPersonaje::MUERTO)) return;
        }
        if (m_tiempoEnvenenado <= 0.0f)
        {
            borrarEstado(EstadoPersonaje::ENVENENADO);
        }
    }

    if (yaTieneEstado(EstadoPersonaje::MOJADO))
    {
        m_tiempoMojado -= deltaTime;
        if (m_tiempoMojado <= 0.0f)
        {
            borrarEstado(EstadoPersonaje::MOJADO);
        }
    }

    if (yaTieneEstado(EstadoPersonaje::CASTEANDO))
    {
        m_tiempoCasteando -= deltaTime;
        if (m_tiempoCasteando <= 0.0f)
        {
            borrarEstado(EstadoPersonaje::CASTEANDO);
        }
    }

    // Las varitas siguen recargando maná y cooldown aunque esté congelado
    for (Varita& varita : m_varitas)
    {
        varita.update(deltaTime);
    }

    if (yaTieneEstado(EstadoPersonaje::CONGELADO))
    {
        m_tiempoCongelado -= deltaTime;
        if (m_tiempoCongelado <= 0.0f)
        {
            borrarEstado(EstadoPersonaje::CONGELADO);
        }
        else
        {
            return;
        }
    }

    if (m_controlador != nullptr)
    {
        m_controlador->actualizar(*this, deltaTime);
    }
}

void Personaje::moverse(const glm::vec3& desplazamiento)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO)) return;

    m_posicion = m_posicion + desplazamiento;
    
    borrarEstado(EstadoPersonaje::IDLE);
    anadirEstado(EstadoPersonaje::VOLANDO);
}

void Personaje::rotar(const glm::vec3& rotacion)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO) || yaTieneEstado(EstadoPersonaje::CASTEANDO)) return;
    m_rotacion  = m_rotacion + rotacion;
}

void Personaje::notificarVida(float vidaAnterior, EntityId fuente, RitmoDanio ritmo) const
{
    if (m_observarVida && m_vida != vidaAnterior) m_observarVida(*this, vidaAnterior, fuente, ritmo);
}

void Personaje::recibirDano(float cantidadDano, EntityId fuente, RitmoDanio ritmo)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO)) return;
    if (cantidadDano < 0.0f)
    {
        aumentarVida(-cantidadDano, fuente);
        return;
    }
    if (cantidadDano == 0.0f) return;

    const float vidaAnterior = m_vida;
    m_vida -= cantidadDano;
    if (m_mostrarMensajes) cout << "Personaje " << m_id << " recibe " << cantidadDano << " de dano. Vida restante: " << m_vida << endl;

    if (m_vida <= 0.0f)
    {
        m_vida = 0.0f;
        m_estadosActuales.clear();
        anadirEstado(EstadoPersonaje::MUERTO);
        if (m_mostrarMensajes) cout << "Personaje " << m_id << " ha muerto." << endl;
    }
    notificarVida(vidaAnterior, fuente, ritmo);
}

void Personaje::aumentarVida(float cantidad, EntityId fuente)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || cantidad <= 0.0f) return;
    const float vidaAnterior = m_vida;
    m_vida += cantidad;
    if (m_vida > m_vidaMax) m_vida = m_vidaMax;
    notificarVida(vidaAnterior, fuente);
}

void Personaje::aplicarEfecto(EffectType efecto, float valor, float duracion)
{
    if(yaTieneEstado(EstadoPersonaje::MUERTO)) return;
    if(efecto == EffectType::Burn)
    {
        anadirEstado(EstadoPersonaje::QUEMADO, duracion);
        m_danoQuemadura = valor;
    }
    else if(efecto == EffectType::Slow)
    {
        // Congelado: los golpes no cuentan (si no, se encadena sin fin)
        if (yaTieneEstado(EstadoPersonaje::CONGELADO)) return;
        ++m_golpesHielo;
        m_tiempoDesdeUltimoHielo = 0.0f;
        if (m_golpesHielo >= GOLPES_PARA_CONGELAR)
        {
            m_golpesHielo = 0;
            anadirEstado(EstadoPersonaje::CONGELADO, duracion);
        }
    }
    else if(efecto == EffectType::Wet)
    {
        anadirEstado(EstadoPersonaje::MOJADO, duracion);
    }
    else if(efecto == EffectType::Poison)
    {
        anadirEstado(EstadoPersonaje::ENVENENADO, duracion);
        m_danoVeneno = valor;
    }
}

void Personaje::aumentarMana(float cantidad)
{
    m_mana += cantidad;
    if(m_mana > m_manaMax) m_mana = m_manaMax;
}

void Personaje::disminuirMana(float cantidad)
{
    m_mana -= cantidad;
    if(m_mana < 0) m_mana = 0;
}

void Personaje::lanzarHechizo()
{
    dispararVaritaActual();
}

void Personaje::lanzarHechizo(int idHechizo)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO)) return;

    anadirEstado(EstadoPersonaje::CASTEANDO);

    float longitud = std::sqrt(m_direccion.x * m_direccion.x + m_direccion.y * m_direccion.y + m_direccion.z * m_direccion.z);
    glm::vec3 direccionDisparo(0.0f, 0.0f, 1.0f);
    if (longitud > 0.0001f)
    {
        direccionDisparo = glm::vec3(m_direccion.x / longitud, m_direccion.y / longitud, m_direccion.z / longitud);
    }

    if (m_gestorHechizos != nullptr) {
        float radioHechizo = 0.5f;
        const auto& catalogo = m_gestorHechizos->getCatalogoHechizos();
        auto it = catalogo.find(idHechizo);
        if (it != catalogo.end()) {
            radioHechizo = it->second.radius;
        }
        float distanciaSeparacion = m_radio + radioHechizo + m_margenCasteo;
        glm::vec3 posicionOrigenHechizo = m_posicion + direccionDisparo * distanciaSeparacion;
        m_gestorHechizos->spawnSpell(idHechizo, posicionOrigenHechizo, direccionDisparo, m_id);
    }
}

void Personaje::anadirVarita(const Varita& varita)
{
    if (m_varitas.size() < MAX_VARITAS) {
        m_varitas.push_back(varita);
        if (m_varitaActual < 0) {
            m_varitaActual = 0;
        }
    }
}

void Personaje::cambiarVarita(int indice)
{
    if (indice >= 0 && indice < static_cast<int>(m_varitas.size())) {
        m_varitaActual = indice;
    }
}

Varita* Personaje::getVaritaActual()
{
    if (m_varitaActual >= 0 && m_varitaActual < static_cast<int>(m_varitas.size())) {
        return &m_varitas[m_varitaActual];
    }
    return nullptr;
}

bool Personaje::dispararVaritaActual()
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO)) return false;
    if (m_gestorHechizos == nullptr || m_varitaActual < 0 || m_varitaActual >= static_cast<int>(m_varitas.size())) return false;
    float longitud = std::sqrt(m_direccion.x * m_direccion.x + m_direccion.y * m_direccion.y + m_direccion.z * m_direccion.z);
    glm::vec3 direccionDisparo(0.0f, 0.0f, 1.0f);
    if (longitud > 0.0001f)
    {
        direccionDisparo = glm::vec3(m_direccion.x / longitud, m_direccion.y / longitud, m_direccion.z / longitud);
    }
    bool disparado = m_varitas[m_varitaActual].intentarDisparar(m_posicion, m_radio, m_margenCasteo, direccionDisparo, m_gestorHechizos, m_id);
    if (disparado) {
        anadirEstado(EstadoPersonaje::CASTEANDO, 0.3f);
    }
    return disparado;
}

void Personaje::setControlador(ControladorPersonaje* nuevoControlador)
 {
    m_controlador = nuevoControlador;
}

int Personaje::getId() const { return m_id; }

float Personaje::getVida() const { return m_vida; }

float Personaje::getMana() const
{
    if (m_varitaActual < 0 || m_varitaActual >= static_cast<int>(m_varitas.size())) return 0.0f;
    return m_varitas[m_varitaActual].getManaActual();
}
float Personaje::getRadio() const { return m_radio; }

glm::vec3 Personaje::getPosicion() const { return m_posicion; }
glm::vec3 Personaje::getRotacion() const { return m_rotacion; }
glm::vec3 Personaje::getDireccion() const { return m_direccion; }

void Personaje::setRotacion(const glm::vec3& nuevaRotacion)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO) || yaTieneEstado(EstadoPersonaje::CASTEANDO)) return;
    m_rotacion = nuevaRotacion;
}

void Personaje::setDireccion(const glm::vec3& nuevaDireccion)
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO) || yaTieneEstado(EstadoPersonaje::CONGELADO)) return;
    m_direccion = nuevaDireccion;
}

void Personaje::setPosicion(const glm::vec3& nuevaPosicion) { m_posicion = nuevaPosicion; }

void Personaje::setRadio(float radio) { m_radio = radio; }

std::vector<EstadoPersonaje> Personaje::getEstados() const
{
    return m_estadosActuales;
}

void Personaje::setGestorHechizos(HechizosGestor* gestor) 
{
    m_gestorHechizos = gestor;
}

HechizosGestor* Personaje::getGestorHechizos() const
{
    return m_gestorHechizos;
}
DatosRenderPersonaje Personaje::obtenerDatosParaGraficar()
{
    return DatosRenderPersonaje 
    {
        m_id,
        m_posicion,
        m_rotacion,
        m_radio,
        m_estadosActuales
    };
}

std::string Personaje::getEstadoPrincipalString() const
{
    if (yaTieneEstado(EstadoPersonaje::MUERTO))    return "dead";
    if (yaTieneEstado(EstadoPersonaje::CONGELADO)) return "frozen";
    if (yaTieneEstado(EstadoPersonaje::QUEMADO))   return "burned";
    if (yaTieneEstado(EstadoPersonaje::ENVENENADO)) return "poisoned";
    if (yaTieneEstado(EstadoPersonaje::MOJADO))    return "wet";
    if (yaTieneEstado(EstadoPersonaje::CASTEANDO)) return "casting";
    if (yaTieneEstado(EstadoPersonaje::VOLANDO))   return "flying";
    return "alive";
}

bool Personaje::cargarDesdeJson(const std::string& rutaArchivoPlayers, const std::string& tipoPersonaje)
{
    std::ifstream archivo(rutaArchivoPlayers);
    if (!archivo.is_open())
    {
        std::cerr << "Error: No se pudo abrir el archivo " << rutaArchivoPlayers << std::endl;
        return false;
    }

    json datosJson;
    archivo >> datosJson;

    if (!datosJson.contains(tipoPersonaje))
    {
        std::cerr << "Error: El tipo '" << tipoPersonaje << "' no existe en " << rutaArchivoPlayers << std::endl;
        return false;
    }

    m_tipoPersonaje = tipoPersonaje;
    const json& info = datosJson[tipoPersonaje];

    if (info.contains("radious"))
    {
        m_radio = info["radious"].get<float>();
    }

    if (info.contains("scale") && info["scale"].is_array() && info["scale"].size() == 3)
    {
        m_escala = glm::vec3(
            info["scale"][0].get<float>(),
            info["scale"][1].get<float>(),
            info["scale"][2].get<float>()
        );
    }

    if (info.contains("stats"))
    {
        const json& stats = info["stats"];
        if (stats.contains("maxHealth"))
        {
            m_vidaMax = stats["maxHealth"].get<float>();
            m_vida = m_vidaMax;
        }
        if (stats.contains("maxMana"))
        {
            m_manaMax = stats["maxMana"].get<float>();
            m_mana = m_manaMax;
        }
        if (stats.contains("castMargin"))
        {
            m_margenCasteo = stats["castMargin"].get<float>();
        }
        if (stats.contains("burnDamagePerSec"))
        {
            m_danoQuemadura = stats["burnDamagePerSec"].get<float>();
        }
    }

    return true;
}

json Personaje::exportarCabeceraJson() const
{
    return json{
        {"type", m_tipoPersonaje.empty() ? "sphere" : m_tipoPersonaje},
        {"position", {m_posicion.x, m_posicion.y, m_posicion.z}},
        {"scale", {m_escala.x, m_escala.y, m_escala.z}}
    };
}

json Personaje::exportarFrameJson() const
{
    return json{
        {"position", {m_posicion.x, m_posicion.y, m_posicion.z}},
        {"rotation", {m_rotacion.x, m_rotacion.y, m_rotacion.z}},
        {"state", getEstadoPrincipalString()}
    };
}

const char* Personaje::getPlayerType() const {
    return m_tipoPersonaje.c_str();
}

void Personaje::setModel(const std::string& m) {
    m_model = m;
}
const char* Personaje::getModel() const {
    return m_model.c_str();
}
