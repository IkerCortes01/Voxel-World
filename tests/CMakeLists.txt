# ============================================================================
# TESTS UNITARIOS (doctest)
# ============================================================================
# doctest está vendorizado en external/doctest: el build funciona sin red.
# Ejecutar con: ctest --test-dir build -C Release --output-on-failure

add_executable(voxel_tests
    test_main.cpp
    test_save_system.cpp
    test_paletted_storage.cpp
    test_world_name.cpp
    test_rng_compat.cpp
    test_inventory.cpp
    test_hacha.cpp
    test_creativo.cpp
    test_cuevas.cpp
    test_maguey.cpp
    test_minerales.cpp
    test_fisica.cpp
    test_maguey_puntas.cpp
    test_celdas_mixtas.cpp
    test_barro.cpp
    test_celdas_compartidas.cpp
    test_compuesto.cpp
    test_maguey_organico.cpp
    test_derrumbe.cpp
    test_arena_granular.cpp
    test_fusion_materiales.cpp
    test_cueva_submarina.cpp
    test_apilado.cpp
    test_subida_apilado.cpp
    test_texturas_existen.cpp
    test_soporte_pared.cpp
    test_aterrizaje.cpp
    test_biznaga.cpp
    test_agua_niveles.cpp
    test_agave_azul.cpp
    test_agave_abisaii.cpp
    test_caras_ocultas.cpp
    test_maguey_conexion.cpp
    test_maguey_cosecha.cpp
    test_ocote.cpp
    test_pecari_spawn.cpp
    test_pecari_repoblacion.cpp
    test_pecari_entidad.cpp
    test_pecari_mundo.cpp
    test_pecari_cuerpo.cpp
    test_pecari_malla.cpp
    test_pecari_atlas.cpp          # PEDIDO 2026-12-17: el atlas de la lamina del usuario
    test_pecari_labios.cpp         # PEDIDO 2026-12-17: el pecari de labios blancos
    test_calidad_pecari.cpp        # PEDIDO 2026-12-22: "mejora la calidad" (pecari oscuro, volteo stb, iconos)
    test_pecari_pulido.cpp
    test_perfil.cpp
    test_ocotales.cpp
    test_streaming.cpp
    test_revision_malla.cpp
    test_textura_tuna.cpp
    test_tinte_bioma.cpp
    test_caida_penca.cpp
    test_espacio_jugador.cpp
    test_teclas_menu.cpp
    test_renombrar_mundo.cpp
    test_penca_jugador.cpp
    test_nopal_arborescente.cpp
    test_streaming_estres.cpp
    test_distancia_vision.cpp
    test_altura_mundo.cpp
    test_borde_vecinos.cpp
    test_items_sueltos.cpp
    test_malla_chunk.cpp
    test_creativo_agua.cpp
    test_creativo_completo.cpp
    test_apilado_niveles.cpp
    test_cuerpo_jugador.cpp
    test_hojas_sueltas.cpp
    # test_cristales.cpp se retiro con los bloques de mineral: sus 10 casos
    # comprobaban que cada veta luciera el habito cristalino de su especie
    # (pirita cubica, oro dendritico, diamante octaedrico...) y la "ley" que
    # decidia cuanto soltaba al picarla. Sin minerales no hay nada que probar.
    # La geometria de los cristales sigue en src/CristalMineral.h, sin uso.
    test_dormir.cpp
    test_luz_costura.cpp
    test_rio_cueva.cpp
    test_nopal_sin_tallo.cpp
    test_agua_oclusion.cpp
    test_nopal_mata.cpp
    test_techo_hojas.cpp
    test_luz_sin_emision.cpp
    test_nombre_item.cpp
    test_entero_sobre_capa.cpp
    test_capas_celda.cpp
    test_juntar_niveles.cpp
    test_nopal_de_castilla.cpp
    test_agua_minecraft.cpp
    test_atmosfera.cpp
    test_planta_en_agua.cpp
    test_recoger_con_f.cpp
    test_opciones.cpp
    test_inmediato.cpp
    test_pecari_ragdoll.cpp
    test_pecari_heridas.cpp
    test_pecari_cara.cpp
    test_pecari_cuerpo_vivo.cpp
    test_pecari_cadaver.cpp
    test_pecari_rendimiento.cpp
    test_modelo_jugador.cpp
    test_postura.cpp
    test_animaciones_jugador.cpp
    test_modelo_item3d.cpp
    test_modelos_todos.cpp
    test_viento_cielo.cpp
    test_maguey_colocable.cpp
    test_tablones_niveles.cpp
    test_niveles_cubiertos.cpp
    test_nubes.cpp
    test_clima.cpp
    test_precipitacion.cpp
    test_ambiente.cpp
    test_pecari_postura.cpp
    test_hojas_secas.cpp
    test_fuera_creativo.cpp
    test_relieve.cpp
    test_avatar.cpp
    test_movimiento.cpp
    test_malla_importada.cpp
    test_pisadas.cpp
    test_posturas_hitbox.cpp
    test_musica.cpp
    test_corazon_temperatura.cpp
    test_barras.cpp
    test_nado.cpp
    test_items_tirados.cpp
    test_maguey_espadin.cpp
    test_magueyes_roseta.cpp
    test_formas.cpp
    test_agua_ligera.cpp
    test_agua_real.cpp
    test_orientacion.cpp
    test_charcos.cpp
    test_horno.cpp
    test_minerales_cristal.cpp
    test_barro_al_sol.cpp
    test_mezquite_hacha.cpp
    test_anadidos.cpp
    test_quimica.cpp
    test_quimica_900.cpp
    test_materia.cpp
    test_vhfe.cpp
    test_chapuzon.cpp
    test_flora3d.cpp
    test_follaje3d.cpp
    test_follaje_arbol.cpp
    test_crecimiento_arbol.cpp
    test_granizo_suelo.cpp
    test_chorro_agua.cpp
    test_cascada_viva.cpp
    test_catalogo_creativo.cpp
    test_espuma.cpp
    test_oceano_olas.cpp
    test_hierba_3d.cpp
    test_suelto_en_suelo.cpp
    test_cesped_denso.cpp
    test_musgo_enredadera.cpp
    test_musgo_gpu.cpp
    test_pisada_pasto.cpp
    test_calidad_adaptativa.cpp
    test_cuevas_clasicas.cpp
    test_hidrografia.cpp
    test_flores.cpp
    test_colibri_especies.cpp
    test_colibri_berilo.cpp
    test_colibri_pico_ancho.cpp
    test_colibri_anim.cpp
    test_colibri_huevo.cpp
    test_colibri_vida.cpp
    test_colibri_carga.cpp
    test_arranque.cpp
    test_arranque_rend2.cpp
    test_celdas_juntas.cpp
    test_sonido_bloque.cpp
    test_obsidiana.cpp
    test_palas_lanzas.cpp
    test_cuenta.cpp
    test_texto_utf8.cpp
    test_clic_boton.cpp
    test_alineacion_bloques.cpp
    test_techo_pilar.cpp
    test_raiz_palos.cpp
    test_machacar_piedra.cpp
    test_pinos_mexicanos.cpp
    test_nopal_solo_pencas.cpp
    test_niveles_naturales.cpp
    test_geometria_voxel.cpp
    test_culling_volumen.cpp
    test_menu_pausa.cpp
    test_menu_vivo.cpp
    test_libro_recetas.cpp
    test_estructura_motor.cpp      # PEDIDO 2026-12-23: "refines la estructura del motor" (Motor.h + src/motor/)

    # ⚠️ ESTOS SIETE LLEVABAN TIEMPO FUERA DEL BUILD SIN QUE NADIE LO SUPIERA.
    #
    # Estaban escritos, versionados y en esta misma carpeta, pero nadie los
    # habia anadido a esta lista: 1.380 lineas y 71 casos que PARECIAN
    # cobertura y no ejecutaban nada. Se detecto comparando los TEST_CASE del
    # disco (949) con los que reportaba ctest (878).
    #
    # La lista es explicita a proposito (un file(GLOB) no reacciona a los
    # ficheros nuevos sin volver a configurar), asi que la regla es: el
    # fichero de test se anade AQUI en el mismo commit que se crea.
    test_aguamiel.cpp
    test_maguey_bugs.cpp
    test_maguey_ciclo.cpp
    test_maguey_escala.cpp
    test_maguey_hitbox.cpp
    test_maguey_modelo.cpp
    test_maguey_punta.cpp
    test_predecod.cpp
    test_ultimo_buscado.cpp
)

target_include_directories(voxel_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/external
)

# test_save_system.cpp incluye SaveSystem.cpp entero para alcanzar SimpleLZ4
# (enlace interno), así que NO se enlaza aquí: daría símbolos duplicados.

if(MSVC)
    target_compile_options(voxel_tests PRIVATE /W4)
    target_compile_definitions(voxel_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# ⭐ LA RAIZ DEL PROYECTO, PARA LOS TESTS QUE MIRAN ARCHIVOS
#
# test_texturas_existen.cpp comprueba que toda textura que el codigo pide
# existe de verdad en disco. Para eso necesita saber donde esta el arbol, y
# adivinarlo con rutas relativas no funciona: los tests se ejecutan desde
# sitios distintos segun se lancen con ctest, a mano o desde el IDE.
#
# Cuando no lo encontraba, esos tests se "omitian" y pasaban sin comprobar
# nada -- que es peor que fallar, porque da falsa seguridad.
target_compile_definitions(voxel_tests PRIVATE
    RAIZ_PROYECTO="${PROJECT_SOURCE_DIR}")

add_test(NAME unit_tests COMMAND voxel_tests)
