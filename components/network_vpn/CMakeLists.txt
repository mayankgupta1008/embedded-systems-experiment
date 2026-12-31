idf_component_register(
  SRCS "network_vpn.cpp"
  INCLUDE_DIRS "include"
  PRIV_REQUIRES
    framework-arduinoespressif32
    camm2325__microlink
    wifi_setup
    log
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
