idf_component_register(
  SRCS "storage_sd.cpp"
  INCLUDE_DIRS "include"
  REQUIRES fatfs
  PRIV_REQUIRES
    framework-arduinoespressif32
    log
)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter)
