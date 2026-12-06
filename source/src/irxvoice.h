#pragma once

#ifdef _WIN32
#define IRXVOICE_API __declspec(dllexport)
#else
#define IRXVOICE_API
#endif

extern "C" {

IRXVOICE_API bool irxvoice_init();

IRXVOICE_API bool irxvoice_connect(
    const char* host,
    unsigned short port,
    const char* player_name,
    const char* unused
);

IRXVOICE_API void irxvoice_update();

IRXVOICE_API void irxvoice_set_ptt(bool pressed);

IRXVOICE_API bool irxvoice_is_connected();

IRXVOICE_API void irxvoice_disconnect();

IRXVOICE_API void irxvoice_shutdown();

}
