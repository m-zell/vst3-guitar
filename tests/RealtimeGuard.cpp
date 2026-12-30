#include "RealtimeGuard.h"

#include <cstddef>
#include <cstdlib>
#include <new>

namespace
{
thread_local bool watching = false;
thread_local int count = 0;

[[maybe_unused]] void note() noexcept
{
    if (watching)
        ++count;
}
} // namespace

RealtimeGuard::RealtimeGuard() noexcept
{
    count = 0;
    watching = true;
}
RealtimeGuard::~RealtimeGuard()
{
    watching = false;
}
int RealtimeGuard::violations() const noexcept
{
    return count;
}

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    #define GUARD_SANITIZED 1
#elif defined(__has_feature)
    #if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
        #define GUARD_SANITIZED 1
    #endif
#endif

#ifndef GUARD_SANITIZED // the sanitizers replace the same functions

    #if defined(__linux__) && defined(__GLIBC__)

        #include <dlfcn.h>
        #include <pthread.h>

// operator new ends up in malloc, so this covers both
extern "C"
{
    void* __libc_malloc(size_t);
    void __libc_free(void*);
    void* __libc_realloc(void*, size_t);
    void* __libc_calloc(size_t, size_t);

    void* malloc(size_t size)
    {
        note();
        return __libc_malloc(size);
    }
    void free(void* memory)
    {
        note();
        __libc_free(memory);
    }
    void* realloc(void* memory, size_t size)
    {
        note();
        return __libc_realloc(memory, size);
    }
    void* calloc(size_t number, size_t size)
    {
        note();
        return __libc_calloc(number, size);
    }
    int pthread_mutex_lock(pthread_mutex_t* mutex)
    {
        using Function = int (*)(pthread_mutex_t*);
        static const auto original = reinterpret_cast<Function>(dlsym(RTLD_NEXT, "pthread_mutex_lock"));
        note();
        return original(mutex);
    }
}

    #else

void* operator new(size_t size)
{
    note();
    if (auto* memory = std::malloc(size > 0 ? size : 1))
        return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept
{
    note();
    std::free(memory);
}
void operator delete(void* memory, size_t) noexcept
{
    note();
    std::free(memory);
}

    #endif
#endif
