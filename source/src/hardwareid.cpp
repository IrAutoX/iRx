#include "cube.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#ifdef WIN32
#include <windows.h>
#endif
extern void sha512(uchar *hash, const uchar *msg, int msglen);
#ifdef WIN32
static bool valid_serial_text(const char *s)
{
    if(!s || strlen(s) != 32) return false;
    for(int i = 0; i < 32; ++i)
        if(!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}
static bool read_smbios_material(char *material, size_t capacity)
{
    typedef UINT (WINAPI *getfirmware_fn)(DWORD, DWORD, PVOID, DWORD);
    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    getfirmware_fn getfirmware = kernel ? (getfirmware_fn)GetProcAddress(kernel, "GetSystemFirmwareTable") : NULL;
    if(!getfirmware) return false;
    const DWORD provider = 0x52534D42;
    UINT needed = getfirmware(provider, 0, NULL, 0);
    if(needed < 16 || needed > 1024 * 1024) return false;
    BYTE *raw = new BYTE[needed];
    UINT received = getfirmware(provider, 0, raw, needed);
    if(received < 16) { delete[] raw; return false; }
    DWORD table_length = 0;
    memcpy(&table_length, raw + 4, sizeof(table_length));
    size_t end = 8 + (size_t)table_length;
    if(end > received) end = received;
    char board_serial[160] = "";
    char system_uuid[40] = "";
    const BYTE *cur = raw + 8;
    while(cur + 4 <= raw + end)
    {
        BYTE type = cur[0], structure_length = cur[1];
        if(structure_length < 4 || cur + structure_length > raw + end) break;
        const BYTE *strings = cur + structure_length;
        const BYTE *limit = raw + end;
        if(type == 2 && structure_length >= 8 && cur[7])
        {
            int wanted = cur[7], index = 1;
            const BYTE *item = strings;
            while(item < limit && *item)
            {
                const BYTE *terminator = (const BYTE *)memchr(item, 0, limit - item);
                if(!terminator) break;
                if(index == wanted)
                {
                    size_t n = terminator - item;
                    size_t copy = n < sizeof(board_serial) - 1 ? n : sizeof(board_serial) - 1;
                    memcpy(board_serial, item, copy);
                    board_serial[copy] = 0;
                    break;
                }
                item = terminator + 1;
                ++index;
            }
        }
        if(type == 1 && structure_length >= 24)
        {
            bool all_zero = true, all_ff = true;
            for(int i = 0; i < 16; ++i)
            {
                if(cur[8 + i] != 0) all_zero = false;
                if(cur[8 + i] != 0xFF) all_ff = false;
            }
            if(!all_zero && !all_ff)
            {
                for(int i = 0; i < 16; ++i) sprintf(system_uuid + i * 2, "%02x", cur[8 + i]);
                system_uuid[32] = 0;
            }
        }
        const BYTE *next = strings;
        while(next + 1 < limit && !(next[0] == 0 && next[1] == 0)) ++next;
        if(next + 1 >= limit) break;
        cur = next + 2;
    }
    delete[] raw;
    while(board_serial[0] == ' ' || board_serial[0] == '\t')
        memmove(board_serial, board_serial + 1, strlen(board_serial));
    for(char *p = board_serial; *p; ++p) *p = (char)toupper((unsigned char)*p);
    if(!strcmp(board_serial, "DEFAULT STRING") || !strcmp(board_serial, "TO BE FILLED BY O.E.M.") ||
       !strcmp(board_serial, "NOT SPECIFIED") || !strcmp(board_serial, "NONE") || !strcmp(board_serial, "0"))
        board_serial[0] = 0;
    if(!board_serial[0] && !system_uuid[0]) return false;
    _snprintf(material, capacity - 1, "IrAutoX-iRx-HWID-v1|%s|%s", board_serial, system_uuid);
    material[capacity - 1] = 0;
    return true;
}
static bool serial_file_path(char *filename, size_t capacity)
{
    char appdata[MAX_PATH];
    DWORD length = GetEnvironmentVariableA("APPDATA", appdata, MAX_PATH);
    if(!length || length >= MAX_PATH) return false;
    char root[MAX_PATH], folder[MAX_PATH];
    _snprintf(root, sizeof(root) - 1, "%s\\IrAutoX", appdata);
    root[sizeof(root) - 1] = 0;
    CreateDirectoryA(root, NULL);
    _snprintf(folder, sizeof(folder) - 1, "%s\\iRx", root);
    folder[sizeof(folder) - 1] = 0;
    CreateDirectoryA(folder, NULL);
    _snprintf(filename, capacity - 1, "%s\\player.serial", folder);
    filename[capacity - 1] = 0;
    return true;
}
#endif
const char *getplayerserial()
{
    static char serial[33] = "";
    if(serial[0]) return serial;
#ifdef WIN32
    char filename[MAX_PATH];
    if(!serial_file_path(filename, sizeof(filename))) return serial;
    FILE *file = fopen(filename, "rb");
    if(file)
    {
        char saved[80] = "";
        if(fgets(saved, sizeof(saved), file))
        {
            saved[strcspn(saved, "\r\n")] = 0;
            if(valid_serial_text(saved))
            {
                memcpy(serial, saved, 33);
                fclose(file);
                return serial;
            }
        }
        fclose(file);
    }
    char material[512];
    if(!read_smbios_material(material, sizeof(material))) return serial;
    uchar digest[64];
    sha512(digest, (const uchar *)material, (int)strlen(material));
    for(int i = 0; i < 16; ++i) sprintf(serial + i * 2, "%02x", digest[i]);
    serial[32] = 0;
    file = fopen(filename, "wb");
    if(file) { fwrite(serial, 1, 32, file); fwrite("\n", 1, 1, file); fclose(file); }
#endif
    return serial;
}
