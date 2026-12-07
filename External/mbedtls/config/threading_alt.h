/* Mutex type for MBEDTLS_THREADING_ALT. Core/Tls installs std::mutex based functions at start-up. */
#ifndef POKEGIFTPLUS_MBEDTLS_THREADING_ALT_H
#define POKEGIFTPLUS_MBEDTLS_THREADING_ALT_H

typedef struct mbedtls_threading_mutex_t {
    void *mutex;    /* std::mutex*, owned */
    char is_valid;
} mbedtls_threading_mutex_t;

#endif
