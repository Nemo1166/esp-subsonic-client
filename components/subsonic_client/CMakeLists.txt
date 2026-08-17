idf_component_register(
    SRCS "subsonic_auth.c" "subsonic_api.c" "subsonic_json.c" "subsonic_url.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_client mbedtls
    PRIV_REQUIRES cjson
)