// Los globales que inyectan o secuestran la entrada se niegan a todo cliente.
//
// Antes de agregarlos a la lista, caían en `Gravedad::NINGUNA`, que el filtro
// deja pasar: esquivaban la fila del teclado virtual y cualquier programa podía
// escribir o bloquear la entrada sin que nada lo anotara.
#include "vigilancia.hpp"

#include <cstdio>

namespace
{
int fallos = 0;

void comprobar(bool condicion, const char *que)
{
    if (condicion)
    {
        std::printf("  ok   %s\n", que);
    } else
    {
        std::printf("  MAL  %s\n", que);
        ++fallos;
    }
}
} // namespace

int main()
{
    using vasak::Decision;
    using vasak::Gravedad;

    std::printf("Los globales de entrada se niegan\n");
    for (const char *protocolo :
        {"zwp_input_method_manager_v2", "zwp_input_method_v1", "zwp_input_panel_v1",
         "ext_transient_seat_manager_v1", "zwlr_input_inhibit_manager_v1"})
    {
        comprobar(vasak::gravedad_de(protocolo) != Gravedad::NINGUNA, protocolo);
        comprobar(vasak::decidir("/usr/bin/foo", protocolo) == Decision::NEGAR,
            "un programa cualquiera no lo obtiene");
    }

    std::printf("\nEl KVM de vasak-connect conserva lo suyo\n");
    comprobar(vasak::decidir("/usr/bin/vasak-connect", "zwlr_virtual_pointer_manager_v1") ==
        Decision::PERMITIR, "el puntero virtual");
    comprobar(vasak::decidir("/usr/bin/vasak-connect", "zwp_virtual_keyboard_manager_v1") ==
        Decision::PERMITIR, "el teclado virtual");

    std::printf("\n%s\n", fallos == 0 ? "Todo bien." : "Hay fallos.");
    return fallos == 0 ? 0 : 1;
}
