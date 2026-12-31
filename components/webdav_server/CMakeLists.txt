idf_component_register(
  SRCS "webdav_server.cpp"
  INCLUDE_DIRS "include"
  REQUIRES
    storage_sd
    esp_http_server
    esp_timer
    heap
    log
    mbedtls
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
