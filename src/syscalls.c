#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

/* Symbols provided by the linker script */
extern char end;
extern char _sstack;

/* Current heap boundary */
static char *heap_end = NULL;

void *_sbrk(ptrdiff_t incr)
{
    if (heap_end == NULL)
    {
        heap_end = &end;
    }

    uintptr_t current = (uintptr_t)heap_end;
    uintptr_t heap_start = (uintptr_t)&end;
    uintptr_t stack_limit = (uintptr_t)&_sstack;

    if (incr > 0)
    {
        uintptr_t amount = (uintptr_t)incr;

        if (current > stack_limit ||
            amount > stack_limit - current)
        {
            errno = ENOMEM;
            return (void *)-1;
        }

        heap_end = (char *)(current + amount);
    }
    else if (incr < 0)
    {
        uintptr_t amount = (uintptr_t)(-(incr + 1)) + 1;

        if (current < heap_start ||
            amount > current - heap_start)
        {
            errno = ENOMEM;
            return (void *)-1;
        }

        heap_end = (char *)(current - amount);
    }

    return (void *)current;
}

/* Минимальные заглушки newlib для автономной прошивки без ОС. */
int _close(int file)
{
    (void)file;
    return -1;
}

int _fstat(int file, struct stat *status)
{
    (void)file;
    status->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int file)
{
    (void)file;
    return 1;
}

int _lseek(int file, int offset, int direction)
{
    (void)file;
    (void)offset;
    (void)direction;
    return 0;
}

int _read(int file, char *buffer, int length)
{
    (void)file;
    (void)buffer;
    (void)length;
    return 0;
}

int _write(int file, char *buffer, int length)
{
    (void)file;
    (void)buffer;
    return length;
}

void _exit(int status)
{
    (void)status;
    while (1)
    {
    }
}

int _kill(int pid, int signal)
{
    (void)pid;
    (void)signal;
    errno = EINVAL;
    return -1;
}

int _getpid(void)
{
    return 1;
}
