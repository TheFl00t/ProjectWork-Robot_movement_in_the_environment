# Копіює файл SRC у DST лише тоді, коли DST ще немає.
# Налаштування, карти і профілі програма сама переписує поруч із .exe,
# тому збірка не повинна щоразу затирати їх файлами з папки проєкту.
# Виклик: cmake -DSRC=<звідки> -DDST=<куди> -P tools/copy_if_missing.cmake
if(NOT EXISTS "${DST}")
    get_filename_component(dstDir "${DST}" DIRECTORY)
    file(MAKE_DIRECTORY "${dstDir}")
    configure_file("${SRC}" "${DST}" COPYONLY)
endif()
