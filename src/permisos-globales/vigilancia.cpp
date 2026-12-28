#include "vigilancia.hpp"

#include <array>
#include <cstdio>
#include <format>
#include <string_view>
#include <unistd.h>

namespace vasak
{
namespace
{
struct Entrada
{
    const char *protocolo;
    Gravedad gravedad;
    const char *para_que;
};

// La lista salió de enumerar los globals de una sesión real con `wayland-info`
// y de mirar qué hace cada uno, no de copiar la de otro proyecto.
//
// Los dos pares `zwlr_`/`ext_` están completos a propósito. La lista por
// omisión de Wayfire para `security-context-v1` nombra sólo los `zwlr_`, así
// que oculta el protocolo viejo y deja pasar el nuevo, que hace lo mismo.
//
// Esta lista tiene que cubrir la de `privileged_protocols` de
// `security-context-v1` en `vasak-desktop-settings/etc/skel/.config/wayfire.ini`.
// Son dos listas de lo mismo en dos repositorios, o sea dos que se pueden
// separar: si acá falta uno que allá se oculta, la semana de medición no ve
// quién lo pide y la lista de permitidos se decide sin ese dato. Hay una prueba
// que lo comprueba contra una copia.
constexpr std::array<Entrada, 23> CONOCIDOS{{
    // Ver lo que la persona hace.
    {"zwlr_screencopy_manager_v1", Gravedad::ESPIA, "capturar la pantalla"},
    {"ext_image_copy_capture_manager_v1", Gravedad::ESPIA, "capturar la pantalla (reemplazo estándar)"},
    {"ext_output_image_capture_source_manager_v1", Gravedad::ESPIA, "elegir qué pantalla capturar"},
    {"zwlr_export_dmabuf_manager_v1", Gravedad::ESPIA, "exportar el framebuffer"},
    {"zwlr_data_control_manager_v1", Gravedad::ESPIA, "leer el portapapeles sin foco"},
    {"ext_data_control_manager_v1", Gravedad::ESPIA, "leer el portapapeles sin foco (reemplazo estándar)"},
    {"zwlr_foreign_toplevel_manager_v1", Gravedad::ESPIA, "enumerar ventanas y títulos"},
    {"ext_foreign_toplevel_list_v1", Gravedad::ESPIA, "enumerar ventanas y títulos (reemplazo estándar)"},

    // Escribir en lugar de la persona.
    {"zwp_virtual_keyboard_manager_v1", Gravedad::ESPIA, "escribir teclas en cualquier ventana"},
    {"zwlr_virtual_pointer_manager_v1", Gravedad::ESPIA, "mover el puntero y hacer clic"},
    {"zwp_keyboard_shortcuts_inhibit_manager_v1", Gravedad::ESPIA, "quedarse con los atajos del escritorio"},
    // El método de entrada (IME) hace lo del teclado virtual y una cosa más:
    // inyecta texto con `commit_string` y toma el teclado, con lo que además lee
    // lo que se tipea. Un cliente cualquiera con esto es un keylogger que
    // escribe, y esquivaba la fila del teclado virtual por no estar en esta
    // lista. Van las dos variantes que puede ofrecer este Wayfire (wlroots
    // 0.20): la v2 del núcleo, viva por omisión, y la v1 del plugin
    // `input-method-v1`, que VasakOS no carga hoy pero que un cliente vería si
    // alguien lo habilita.
    {"zwp_input_method_manager_v2", Gravedad::ESPIA, "inyectar texto y espiar el teclado"},
    {"zwp_input_method_v1", Gravedad::ESPIA, "inyectar texto y espiar el teclado (variante vieja)"},
    // Éste pide foco, así que no se lee en segundo plano como los de
    // `data_control`. Va igual: es la selección del medio, y quien la lee ve lo
    // que se acaba de marcar en otra ventana.
    {"zwp_primary_selection_device_manager_v1", Gravedad::ESPIA, "leer la selección del medio"},

    // Mandar sobre la sesión. No leen nada, pero deciden qué se ve.
    {"ext_session_lock_manager_v1", Gravedad::GOBIERNA, "ser la pantalla de bloqueo"},
    {"zwlr_layer_shell_v1", Gravedad::GOBIERNA, "dibujar por encima de todo"},
    {"zwlr_output_manager_v1", Gravedad::GOBIERNA, "reconfigurar las pantallas"},
    {"zwlr_output_power_manager_v1", Gravedad::GOBIERNA, "apagar y encender las pantallas"},
    {"zwlr_gamma_control_manager_v1", Gravedad::GOBIERNA, "cambiar el color de las pantallas"},
    // El protocolo propio de Wayfire para los clientes del escritorio. Es por
    // donde el panel se dibuja, así que va a aparecer en el registro todos los
    // días; está justamente para saber **quién más** lo pide.
    {"zwf_shell_manager_v2", Gravedad::GOBIERNA, "el protocolo privilegiado del escritorio"},

    // El panel del IME v1: lo publica el mismo plugin `input-method-v1` que
    // `zwp_input_method_v1`, y coloca una superficie overlay privilegiada por
    // encima de otras ventanas. No inyecta ni lee —por eso GOBIERNA, no
    // ESPIA—, pero en manos de cualquiera es colocación de overlay para
    // spoofing. Va junto a su par para no dejar media puerta abierta cuando el
    // plugin esté cargado.
    {"zwp_input_panel_v1", Gravedad::GOBIERNA, "dibujar el panel del IME por encima"},

    // Mandar sobre la entrada de toda la sesión, no sobre una ventana.
    // `transient_seat` crea un `seat` nuevo; con teclado y puntero virtuales es
    // otra vía de inyectar entrada sin pasar por el seat real. Lo ofrece el
    // núcleo (wlroots 0.20) y no lo pide nada del escritorio.
    {"ext_transient_seat_manager_v1", Gravedad::GOBIERNA, "crear un seat para inyectar entrada"},
    // `input_inhibit` deja a toda la sesión sin teclado ni puntero mientras lo
    // tiene tomado (DoS). wlroots 0.20 ya no lo ofrece —lo reemplazó
    // `ext-session-lock`—, así que hoy esta fila no liga nada; va para que no
    // caiga en el PERMITIR abierto si una versión futura vuelve a exponerlo. El
    // global del manager se llama `zwlr_input_inhibit_manager_v1`, no
    // `_inhibitor_`.
    {"zwlr_input_inhibit_manager_v1", Gravedad::GOBIERNA, "dejar la sesión sin entrada"},
}};

const Entrada *buscar(std::string_view protocolo)
{
    for (const auto& entrada : CONOCIDOS)
    {
        if (protocolo == entrada.protocolo)
        {
            return &entrada;
        }
    }

    return nullptr;
}
} // namespace

Gravedad gravedad_de(const std::string& protocolo)
{
    const Entrada *entrada = buscar(protocolo);
    return entrada ? entrada->gravedad : Gravedad::NINGUNA;
}

const char *para_que_sirve(const std::string& protocolo)
{
    const Entrada *entrada = buscar(protocolo);
    return entrada ? entrada->para_que : "";
}

namespace
{
/** Lo que un binario del escritorio tiene permitido pedir. */
struct Permission
{
    const char *binary;
    /** Terminada en `nullptr`. */
    std::array<const char *, 5> protocols;
};

/**
 * Quién puede pedir qué, leído en el código de cada componente.
 *
 * Cada fila se justifica sola, y la que no se pueda justificar no va: una
 * entrada de más es exactamente el agujero que esto viene a tapar.
 *
 * Las rutas son absolutas porque es lo que devuelve `/proc/<pid>/exe`, y
 * absolutas es lo que las hace un límite: escribir en `/usr/bin` pide root, así
 * que un programa del usuario no puede ponerse en el lugar de uno de éstos.
 */
/// El tamaño lo cuenta el compilador, y eso es a propósito.
///
/// Estaba escrito a mano —`std::array<Permission, 14>`— y sacar una fila sin
/// corregir el número dejaba una entrada vacía al final, con la ruta en
/// `nullptr`. Las pruebas no fallaban con un mensaje: se caían con SIGSEGV al
/// recorrerla. Con `to_array` no hay número que mantener.
constexpr auto ALLOWED = std::to_array<Permission>({
    // El escritorio y lo que dibuja encima de todo.
    // Y, desde el historial del portapapeles (vasak-desktop#217), `ext-data-control`
    // para leer la selección en segundo plano: eso es el historial, con su exclusión
    // de secretos y sólo en memoria. Es el permiso de «espía» más fuerte de la lista
    // —el escritorio ve cada cosa que se copia—, y se justifica por ser esa función,
    // de un binario del sistema. Sólo el `ext_` estándar, que es el que el vigía
    // liga; el `zwlr_` viejo no.
    {"/usr/bin/vasak-desktop", {"zwlr_layer_shell_v1", "ext_data_control_manager_v1", nullptr}},
    {"/usr/bin/vasak-flare-daemon", {"zwlr_layer_shell_v1", nullptr}},
    // El lanzador: centrado, encima de todo y con el teclado en exclusiva, que
    // son las tres cosas que una ventana común no puede pedir. Sólo esto: las
    // ventanas abiertas que va a listar se las pide a `vasak-desktop` por D-Bus
    // —que ya tiene `foreign_toplevel`— justamente para no pedirlo acá.
    {"/usr/bin/vasak-prism", {"zwlr_layer_shell_v1", nullptr}},
    // El mini reproductor de Resonance: anclado abajo a la derecha y encima de
    // las ventanas, que una ventana común no puede pedir. Sólo la capa: no
    // toma el teclado en exclusiva, no enumera ventanas ni captura. Sin esta
    // fila se abre como ventana común y Resonance la acomoda en la esquina por
    // el IPC de Wayfire, que es el plan B (vasak-resonance#86).
    {"/usr/bin/vasak-resonance", {"zwlr_layer_shell_v1", nullptr}},
    // La superficie de selección tapa todo, panel incluido, y desde que toma
    // los píxeles por su cuenta también captura: ver el bloque de `grim` más
    // abajo.
    {"/usr/bin/vasak-shot",
     {"zwlr_layer_shell_v1", "zwlr_screencopy_manager_v1",
      "ext_image_copy_capture_manager_v1", "ext_output_image_capture_source_manager_v1", nullptr}},
    // El helper de captura de la segunda pantalla (vasak-connect, #28). El
    // teléfono es un display tonto: `vasak-connect` crea una salida `HEADLESS-N`
    // por el IPC de Wayfire y spawnea este binario, que captura esa salida y la
    // manda por la red. Sólo captura, con los tres protocolos de `vasak-shot`
    // —el `zwlr_` viejo y los dos `ext_` nuevos—, porque cuál ofrece el
    // compositor cambia sin avisar.
    //
    // No lleva `zwlr_output_manager_v1`: la salida headless toma su modo y
    // refresco del IPC de Wayfire que ya la crea (`wayfire/create-headless-output`),
    // no del protocolo privilegiado de output-management. Dárselo de menos
    // (least-privilege) hace que una captura comprometida no pueda tocar el
    // layout de los monitores físicos.
    {"/usr/bin/vasak-connect-screencast",
     {"zwlr_screencopy_manager_v1", "ext_image_copy_capture_manager_v1",
      "ext_output_image_capture_source_manager_v1", nullptr}},
    {"/usr/bin/slurp", {"zwlr_layer_shell_v1", nullptr}},

    // La pantalla de bloqueo, que es **un binario aparte** del gestor de
    // sesión aunque los publique el mismo paquete: `vasak-session-manager` es
    // el greeter y corre antes de la sesión, contra otro compositor; el que
    // toma `ext-session-lock` acá adentro es `vasak-lock-screen`
    // (`src/lock_main.rs`, vía `libgtk-session-lock`), y es a quien lo
    // invocan tanto `command_lock` de wayfire.ini como `vasak-idle.service`.
    //
    // Acá antes decía `vasak-session-manager` y `gtklock`, y las dos estaban
    // mal: el greeter no lo pide nunca y `gtklock` quedó reemplazado —lo dice
    // el propio `vasak-idle.service`—. Con esa fila el bloqueo no se tomaba y
    // la pantalla **no se bloqueaba**: `gtk_session_lock_is_supported()`
    // devuelve 0, `acquire()` corta con «el compositor no implementa
    // ext-session-lock» y la sesión sigue a la vista al suspender.
    {"/usr/bin/vasak-lock-screen", {"ext_session_lock_manager_v1", nullptr}},

    // Pulsación larga: el selector se dibuja encima y escribe el carácter
    // elegido. Teclado y no puntero — lo comprobado en su código.
    {"/usr/bin/vasak-press-and-hold",
     {"zwlr_layer_shell_v1", "zwp_virtual_keyboard_manager_v1", nullptr}},

    // El daemon de vasak-connect, para el KVM (vasak-connect#27): inyecta el
    // input del teléfono pareado en la sesión. Necesita el puntero virtual
    // (mover y hacer clic) y el teclado virtual (escribir teclas). Los dos
    // protocolos están clasificados `ESPIA` arriba, así que sin esta fila el
    // vigía no se los liga y el control remoto no funciona. La segunda puerta
    // —la capacidad `input` revocable por el usuario— la decide vasak-permissions
    // en runtime; acá sólo se habilita que el binario del sistema pueda pedirlos.
    {"/usr/bin/vasak-connect",
     {"zwlr_virtual_pointer_manager_v1", "zwp_virtual_keyboard_manager_v1", nullptr}},

    // `grim` **no** está, y sacarlo es el punto de este cambio.
    //
    // Estaba porque `vasak-shot` no tomaba los píxeles: lo llamaba a él. Pero
    // esta lista es por ejecutable y `grim` lo puede correr cualquiera, así que
    // estar acá lo convertía en el intermediario de todo el mundo: un guion de
    // dos líneas —`grim "$1"`— capturaba la pantalla entera sin estar
    // permitido, medido en una sesión de verdad. El permiso de compartir
    // pantalla se saltaba pidiéndoselo a la herramienta que sí lo tenía.
    //
    // Ahora `vasak-shot` habla `zwlr_screencopy` por su cuenta y `grim` queda
    // como cualquier otro programa. Lo que eso cuesta, dicho de frente: `grim`
    // a mano en una terminal deja de sacar capturas. Es el precio de que el
    // permiso signifique algo, y queda la vía de escape de `permitidos_extra`
    // para quien lo necesite en su equipo.
    // El portal, que es el camino por el que un programa de terceros pide la
    // pantalla **con una pregunta de por medio**. Negárselo rompería todo
    // compartir pantalla, que es lo contrario de lo que esto busca.
    {"/usr/lib/xdg-desktop-portal-wlr",
     {"zwlr_screencopy_manager_v1", "zwlr_export_dmabuf_manager_v1",
      "ext_image_copy_capture_manager_v1", "ext_output_image_capture_source_manager_v1", nullptr}},

    // El portapapeles. Copiar y pegar desde la terminal y desde `vasak-shot`.
    {"/usr/bin/wl-copy",
     {"zwlr_data_control_manager_v1", "ext_data_control_manager_v1",
      "zwp_primary_selection_device_manager_v1", nullptr}},
    {"/usr/bin/wl-paste",
     {"zwlr_data_control_manager_v1", "ext_data_control_manager_v1",
      "zwp_primary_selection_device_manager_v1", nullptr}},

    // Luz nocturna, apagado de pantalla y configuración de monitores. Los tres
    // los invoca `vasak-settings`, que no habla Wayland: corre estos programas.
    {"/usr/bin/wlsunset", {"zwlr_gamma_control_manager_v1", nullptr}},
    {"/usr/bin/wlopm", {"zwlr_output_power_manager_v1", nullptr}},
    {"/usr/bin/wlr-randr", {"zwlr_output_manager_v1", nullptr}},
});

/**
 * Lo que agrega la configuración. Ver `fijar_permitidos_extra`.
 *
 * Global porque el filtro lo consulta en cada llamada y no hay dónde colgarlo:
 * `decidir` es una función libre a propósito, para poder probarla sin armar un
 * plugin.
 */
std::set<std::string, std::less<>>& extra()
{
    static std::set<std::string, std::less<>> permitidos;
    return permitidos;
}
} // namespace

void fijar_permitidos_extra(const std::set<std::string, std::less<>>& binarios)
{
    extra() = binarios;
}

Decision decidir(const std::string& binario, const std::string& protocolo)
{
    // Lo que no está vigilado no es asunto de este plugin: la inmensa mayoría de
    // los globals son los normales de Wayland, y negarlos dejaría al escritorio
    // sin poder dibujar una ventana.
    if (gravedad_de(protocolo) == Gravedad::NINGUNA)
    {
        return Decision::PERMITIR;
    }

    // La vía de escape, antes que la tabla: es la que alguien usa cuando algo
    // que esta lista no previó dejó de funcionar.
    if (extra().contains(binario))
    {
        return Decision::PERMITIR;
    }

    for (const auto& entry : ALLOWED)
    {
        if (binario != entry.binary)
        {
            continue;
        }
        for (const char *allowed : entry.protocols)
        {
            if (allowed == nullptr)
            {
                break;
            }
            if (protocolo == allowed)
            {
                return Decision::PERMITIR;
            }
        }
        // Está en la lista, pero no con este protocolo. Se niega igual: la fila
        // dice lo que ese programa usa, no que sea de confianza para todo.
        return Decision::NEGAR;
    }

    return Decision::NEGAR;
}

bool Memoria::es_nuevo(const std::string& binario, const std::string& protocolo)
{
    return vistos.emplace(binario, protocolo).second;
}

std::string binario_de(pid_t pid)
{
    if (pid <= 0)
    {
        return "(sin pid)";
    }

    // `readlink` y no `realpath`: el destino puede no existir —un programa
    // borrado o actualizado mientras corría— y `realpath` devolvería nada,
    // justo en el caso en que más interesa saber qué era.
    const std::string enlace = std::format("/proc/{}/exe", pid);
    std::string destino(4096, '\0');

    const ssize_t largo = ::readlink(enlace.c_str(), destino.data(), destino.size() - 1);
    if (largo <= 0)
    {
        return std::format("pid {} (no se pudo leer)", pid);
    }

    destino.resize(static_cast<std::size_t>(largo));
    return destino;
}
} // namespace vasak
