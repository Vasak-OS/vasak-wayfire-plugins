pruebas = executable('pruebas-vigilancia',
    'vigilancia.cpp',
    dependencies: vigilancia_dep,
    install: false)

test('vigilancia', pruebas)

# Los globales de inyección y secuestro de la entrada se niegan a todo cliente;
# el KVM de vasak-connect conserva el puntero y el teclado virtuales.
pruebas_entrada = executable('pruebas-entrada',
    'entrada.cpp',
    dependencies: vigilancia_dep,
    install: false)

test('entrada', pruebas_entrada)

# El nivel y la palabra del registro del filtro. No lo ve el compilador: `LOGI`
# y `LOGD` compilan igual, y la diferencia son cientos de líneas por arranque.
test('el-registro-no-grita',
    find_program('el-registro-no-grita.sh'))
