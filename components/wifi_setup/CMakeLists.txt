idf_component_register(
  SRCS "wifi_setup.cpp"
  INCLUDE_DIRS "include"
  PRIV_REQUIRES
    framework-arduinoespressif32
    log
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
