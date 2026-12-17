#include <cstdlib>

// Codec2 в embedded-режиме использует эти функции вместо прямого malloc.
// Состояние одного кодека занимает около 10 КБ кучи.
extern "C" void* codec2_malloc(size_t size)
{
    return std::malloc(size);
}

extern "C" void* codec2_calloc(size_t count, size_t size)
{
    return std::calloc(count, size);
}

extern "C" void codec2_free(void* pointer)
{
    std::free(pointer);
}
