// The address of a game that lives on another device (device_address.h).

#include "device_address.h"

#include <cstring>

#include "host_hex.h"

static const char* SCHEME = "device:";
constexpr size_t   KEY_DIGITS = 2 * static_cast<size_t>(NET_KEY_SIZE);

bool device_address_is(const char* content_path)
{
    return content_path != nullptr && std::strncmp(content_path, SCHEME, std::strlen(SCHEME)) == 0;
}

std::string device_address_prefix(const uint8_t* key)
{
    char digits[KEY_DIGITS + 1] = {};
    host_bytes_to_hex(key, NET_KEY_SIZE, digits, sizeof(digits));
    return std::string(SCHEME) + digits + "/";
}

std::string device_address_make(const uint8_t* key, const char* path)
{
    return device_address_prefix(key) + path;
}

bool device_address_key(const char* address, uint8_t* key)
{
    if (!device_address_is(address))
    {
        return false;
    }
    const char* digits = address + std::strlen(SCHEME);
    return std::strlen(digits) >= KEY_DIGITS && (digits[KEY_DIGITS] == '\0' || digits[KEY_DIGITS] == '/') &&
           host_hex_to_bytes(digits, KEY_DIGITS, key, NET_KEY_SIZE);
}

bool device_address_split(const char* address, uint8_t* key, std::string* path)
{
    if (!device_address_key(address, key))
    {
        return false;
    }
    *path = address + std::strlen(SCHEME) + KEY_DIGITS;
    if (path->size() <= 1)
    {
        return false;
    }
    path->erase(0, 1);   // the '/'
    return true;
}

const char* device_address_log_path(const char* address)
{
    const char* slash = device_address_is(address) ? std::strchr(address, '/') : address;
    return slash != nullptr ? slash : "the device";
}
