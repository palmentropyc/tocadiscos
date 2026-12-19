FILE(GLOB_RECURSE fuentes ${CMAKE_SOURCE_DIR}/src/nucleo/*.cpp ${CMAKE_SOURCE_DIR}/src/placa/*.cpp)
idf_component_register(SRCS ${fuentes} EMBED_TXTFILES web/index.html web/roots.pem)
