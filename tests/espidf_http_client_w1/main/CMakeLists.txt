idf_component_register(SRCS "witness.c" REQUIRES esp_http_client tcp_transport esp_event freertos)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_event_post")
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
