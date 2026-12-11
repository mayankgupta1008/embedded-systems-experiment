idf_component_register(
  SRCS
    "main.cpp"
  INCLUDE_DIRS "."
  PRIV_REQUIRES
    storage_sd
    network_vpn
    webdav_server
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
