idf_component_register(
    SRCS "subsonic_auth.c" "subsonic_api.c" "subsonic_json.c" "subsonic_url.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_http_client mbedtls json
)