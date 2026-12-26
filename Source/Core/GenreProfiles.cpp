#include "GenreProfiles.h"
#include <vector>

namespace mi
{
namespace
{
std::vector<GenreProfile> buildProfiles()
{
    std::vector<GenreProfile> p;

    // ---------------------------------------------------------------- Comercial
    p.push_back ({
        Genre::Commercial, "Comercial / Pop / EDM",
        {{ "Sub", "Graves", "Kick / punch", "Medios graves", "Barro (500 Hz)", "Medios", "Presencia voz", "Definición", "Brillo", "Aire" }},
        {{ 2.0f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 2.0f, 2.5f }},
        {{ 3.0f, 2.5f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.5f, 3.0f }},
        {{ 0.6f, 1.0f, 1.0f, 1.0f, 1.0f, 1.1f, 1.2f, 1.0f, 0.9f, 0.6f }},
        100.0f,
        -9.5f, -6.5f,
        6.0f, 9.5f,
        -1.0f,
        8.0f, 13.0f,
        {{ "Revisa el sub del bajo y el high-pass de los elementos que no lo necesitan.",
           "Equilibrio bajo/kick: suele resolverse con sidechain o EQ dinámica.",
           "El punch del kick vive aquí; un realce estrecho puede devolverle pegada.",
           "Zona de calidez; un exceso suele venir de guitarras, pads o voces sin filtrar.",
           "Zona de 'barro': recortes anchos y suaves en pads y bajos ayudan a la claridad.",
           "Cuerpo de voces e instrumentos.",
           "Inteligibilidad de la voz: un exceso cansa, un defecto la entierra.",
           "Definición y ataque: cuidado con la dureza.",
           "Brillo general: shelf suave o excitador.",
           "Aire: shelf alto muy suave, evita sibilancias." }},
        "Limitador de mastering con release moderado; compresión de bus 1–2 dB."
    });

    // ---------------------------------------------------------------- Hardstyle
    p.push_back ({
        Genre::Hardstyle, "Hardstyle",
        {{ "Sub", "Fundamental kick", "Punch kick", "Tail / cuerpo", "Medios bajos", "Medios", "Leads", "Screech / ataque", "Brillo", "Aire" }},
        {{ 1.5f, 0.75f, 0.75f, 1.0f, 1.25f, 1.5f, 1.25f, 1.0f, 1.5f, 2.0f }},
        {{ 3.0f, 3.0f, 2.0f, 1.5f, 1.5f, 1.5f, 1.25f, 1.25f, 1.5f, 2.0f }},
        {{ 0.8f, 1.4f, 1.4f, 1.2f, 1.0f, 1.0f, 1.1f, 1.1f, 0.9f, 0.6f }},
        150.0f,
        -6.0f, -3.5f,
        4.0f, 7.0f,
        -0.3f,
        6.0f, 10.0f,
        {{ "El sub del kick debe ser mono y limpio; ajusta el pitch del tail con la tonalidad.",
           "Fundamental del kick: decide aquí el peso del kick frente a la referencia.",
           "Punch/transiente del kick: retoca el layer de punch o el clipper del kick.",
           "Tail distorsionado: ajusta la EQ post-distorsión del tail o el drive.",
           "Medios bajos: suele acumularse barro entre kick tail y pads.",
           "Medios del lead/reverse bass.",
           "Leads y supersaws: decide aquí su presencia frente al kick.",
           "Ataque del kick y screeches: zona crítica de dureza en clubs.",
           "Brillo de leads y hats.",
           "Aire: reverbs y platos." }},
        "Clipper en el bus del kick + clipper/limitador suave en el master."
    });

    // ---------------------------------------------------------------- Rawstyle
    p.push_back ({
        Genre::Rawstyle, "Rawstyle",
        {{ "Sub", "Fundamental kick", "Punch kick", "Tail raw", "Medios bajos", "Medios", "Screech bajo", "Screech / ataque", "Brillo", "Aire" }},
        {{ 1.5f, 0.75f, 0.75f, 0.9f, 1.0f, 1.25f, 1.0f, 1.0f, 1.5f, 2.0f }},
        {{ 3.0f, 3.0f, 2.0f, 1.5f, 1.5f, 1.25f, 1.25f, 1.0f, 1.5f, 2.0f }},
        {{ 0.8f, 1.4f, 1.4f, 1.3f, 1.0f, 1.0f, 1.2f, 1.3f, 0.9f, 0.6f }},
        180.0f,
        -5.0f, -3.0f,
        3.5f, 6.0f,
        -0.1f,
        5.0f, 9.0f,
        {{ "Sub mono y controlado: el raw kick satura mucho, filtra el sub post-distorsión.",
           "Fundamental del kick raw.",
           "Punch: el raw necesita un punch claro antes del tail.",
           "Tail raw: drive/EQ post-distorsión y formantes.",
           "Medios bajos: limpia barro entre tail y screeches.",
           "Medios de screeches y mid-leads.",
           "Cuerpo de los screeches.",
           "Screeches y ataque del kick: zona donde el raw compite en dureza.",
           "Brillo: hats y FX.",
           "Aire." }},
        "Clipping agresivo del kick y del master; vigila la sobrecarga en true peak."
    });

    // ---------------------------------------------------------------- Hardcore
    p.push_back ({
        Genre::Hardcore, "Hardcore",
        {{ "Sub", "Fundamental kick", "Cuerpo kick", "Distorsión kick", "Medios bajos", "Medios", "Leads", "Ataque", "Brillo", "Aire" }},
        {{ 1.5f, 1.0f, 0.75f, 0.75f, 1.0f, 1.25f, 1.25f, 1.0f, 1.5f, 2.0f }},
        {{ 3.0f, 3.0f, 2.0f, 1.5f, 1.5f, 1.5f, 1.25f, 1.25f, 1.5f, 2.0f }},
        {{ 0.8f, 1.2f, 1.4f, 1.4f, 1.1f, 1.0f, 1.0f, 1.1f, 0.9f, 0.6f }},
        150.0f,
        -5.0f, -3.0f,
        3.5f, 6.0f,
        -0.1f,
        5.0f, 9.0f,
        {{ "Sub mono; en hardcore el sub suele quedar más corto que en hardstyle.",
           "Fundamental del kick hardcore.",
           "Cuerpo del kick: la pegada característica está aquí.",
           "Distorsión del kick: controla el drive y la EQ post-distorsión.",
           "Medios bajos.",
           "Medios.",
           "Leads.",
           "Ataque del kick y leads.",
           "Brillo.",
           "Aire." }},
        "Kick muy saturado/clippeado; limitador del master con poca reducción adicional."
    });

    // ---------------------------------------------------------------- Uptempo
    p.push_back ({
        Genre::Uptempo, "Uptempo",
        {{ "Sub", "Fundamental kick", "Cuerpo kick", "Distorsión kick", "Medios bajos", "Medios", "Leads", "Ataque", "Brillo", "Aire" }},
        {{ 1.5f, 1.0f, 0.75f, 0.75f, 1.0f, 1.25f, 1.25f, 1.0f, 1.5f, 2.0f }},
        {{ 3.0f, 3.0f, 2.0f, 1.5f, 1.5f, 1.5f, 1.25f, 1.25f, 1.5f, 2.0f }},
        {{ 0.7f, 1.2f, 1.4f, 1.4f, 1.2f, 1.0f, 1.0f, 1.1f, 0.9f, 0.6f }},
        180.0f,
        -4.5f, -2.5f,
        3.0f, 5.5f,
        0.0f,
        4.0f, 8.0f,
        {{ "Sub: a 200+ BPM el sub debe ser muy corto y mono.",
           "Fundamental del kick.",
           "Cuerpo del kick.",
           "Distorsión del kick: domina el espectro, compárala con cuidado.",
           "Medios bajos: zona donde el kick distorsionado tapa todo.",
           "Medios.",
           "Leads.",
           "Ataque.",
           "Brillo.",
           "Aire." }},
        "Clipping extremo; la densidad se consigue en el kick, no en el limitador."
    });

    // ---------------------------------------------------------------- Trance
    p.push_back ({
        Genre::Trance, "Trance",
        {{ "Sub", "Kick", "Punch kick", "Bajo rodante", "Medios bajos", "Medios", "Supersaws", "Presencia", "Brillo", "Aire" }},
        {{ 1.5f, 1.0f, 1.0f, 1.25f, 1.5f, 1.5f, 1.25f, 1.25f, 1.5f, 2.0f }},
        {{ 3.0f, 3.0f, 2.5f, 2.0f, 1.5f, 1.25f, 1.0f, 1.0f, 1.25f, 1.5f }},
        {{ 0.7f, 1.2f, 1.2f, 1.1f, 1.0f, 1.0f, 1.3f, 1.2f, 1.1f, 0.9f }},
        120.0f,
        -8.0f, -5.5f,
        5.5f, 8.5f,
        -0.5f,
        7.0f, 11.0f,
        {{ "Sub mono; separa kick y bajo rodante con sidechain.",
           "Kick.",
           "Punch del kick: debe atravesar los supersaws.",
           "Bajo rodante (rolling bass): su equilibrio con el kick es clave.",
           "Medios bajos: los pads acumulan energía aquí.",
           "Medios.",
           "Supersaws: aquí se decide la anchura y el 'muro' del drop.",
           "Presencia de leads y voces.",
           "Brillo: hats, aires de los supersaws.",
           "Aire y reverbs largas." }},
        "Compresión de bus suave + limitador; más rango dinámico que el hard dance."
    });

    return p;
}
} // namespace

const GenreProfile& getGenreProfile (Genre g)
{
    static const std::vector<GenreProfile> profiles = buildProfiles();
    return profiles[(size_t) std::clamp ((int) g, 0, (int) profiles.size() - 1)];
}

const char* genreName (Genre g)
{
    return getGenreProfile (g).name.c_str();
}
} // namespace mi
