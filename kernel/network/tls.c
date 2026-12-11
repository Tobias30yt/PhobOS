#define MBEDTLS_CONFIG_FILE "build/compiled/mbedtls/generated/include/mbedtls/mbedtls_config.h"
#define TF_PSA_CRYPTO_CONFIG_FILE "build/compiled/mbedtls/tf-psa-crypto/include/psa/crypto_config.h"
#include "bootinfo.h"
#include "boot_trace.h"
#include "memory.h"
#include "network.h"
#include "timer.h"
#include <mbedtls/error.h>
#include <mbedtls/platform.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>
#include <psa/crypto_driver_random.h>
#include <sys/random.h>
#include <string.h>

#define TLS_CONNECTIONS 4
#define TLS_HANDLE_BASE 0x40000000

typedef struct {
    int active, socket, handle;
    uint32_t started, timeout;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
} TlsConnection;

extern const unsigned char ph_cacert_pem_start[], ph_cacert_pem_end[];
static TlsConnection connections[TLS_CONNECTIONS];
static mbedtls_x509_crt trusted_roots;
static int roots_ready, crypto_ready;
static unsigned next_handle = 1;
static uint32_t last_tick;
static int64_t extended_ticks;

static void trace_tls_error(int error) {
    char message[128];
    mbedtls_strerror(error, message, sizeof(message));
    boot_trace("[TLS] ");
    boot_trace(message);
    boot_trace("\r\n");
}

static uint32_t remaining(TlsConnection *connection) {
    uint32_t elapsed = timer_get_ticks() - connection->started;
    return elapsed < connection->timeout ? connection->timeout - elapsed : 0;
}

static mbedtls_time_t system_time(mbedtls_time_t *out) {
    if (!boot_info || boot_info->magic != BOOTINFO_MAGIC || !boot_info->unix_time)
        return (mbedtls_time_t)-1;
    mbedtls_time_t now = (mbedtls_time_t)(boot_info->unix_time + timer_get_ticks() / 1000);
    if (out)
        *out = now;
    return now;
}

mbedtls_ms_time_t mbedtls_ms_time(void) {
    uint32_t now = timer_get_ticks();
    extended_ticks += (uint32_t)(now - last_tick);
    last_tick = now;
    return extended_ticks;
}

psa_status_t mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags,
                                          size_t *estimate_bits, uint8_t *output,
                                          size_t output_size) {
    (void)flags;
    if (!estimate_bits || (!output && output_size))
        return PSA_ERROR_INVALID_ARGUMENT;
    size_t written = 0;
    while (written < output_size) {
        ssize_t result = getrandom(output + written, output_size - written, 0);
        if (result <= 0)
            return PSA_ERROR_INSUFFICIENT_ENTROPY;
        written += (size_t)result;
    }
    *estimate_bits = output_size * 8;
    return PSA_SUCCESS;
}

static int socket_error(int result) {
    if (result == PH_NET_TIMEOUT)
        return MBEDTLS_ERR_SSL_TIMEOUT;
    if (result == PH_NET_CLOSED)
        return MBEDTLS_ERR_SSL_CONN_EOF;
    return MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int tls_send(void *context, const unsigned char *data, size_t length) {
    TlsConnection *connection = context;
    uint32_t timeout = remaining(connection);
    if (!timeout)
        return MBEDTLS_ERR_SSL_TIMEOUT;
    int result = ph_net_tcp_send(connection->socket, data, length, timeout);
    return result < 0 ? socket_error(result) : result;
}

static int tls_recv_timeout(void *context, unsigned char *data, size_t capacity,
                            uint32_t timeout) {
    TlsConnection *connection = context;
    uint32_t left = remaining(connection);
    if (!left)
        return MBEDTLS_ERR_SSL_TIMEOUT;
    if (!timeout || timeout > left)
        timeout = left;
    int result = ph_net_tcp_recv(connection->socket, data, capacity, timeout);
    return result < 0 ? socket_error(result) : result;
}

static TlsConnection *lookup(int handle) {
    for (unsigned i = 0; i < TLS_CONNECTIONS; i++)
        if (connections[i].active && connections[i].handle == handle)
            return &connections[i];
    return NULL;
}

static int initialize_crypto(void) {
    if (crypto_ready)
        return 0;
    if (system_time(NULL) < 1577836800)
        return PH_NET_TIME;
    if (mbedtls_platform_set_time(system_time) != 0)
        return PH_NET_TLS;
    if (psa_crypto_init() != PSA_SUCCESS)
        return PH_NET_TLS;
    crypto_ready = 1;
    return 0;
}

static int initialize_roots(void) {
    if (roots_ready)
        return 0;
    mbedtls_x509_crt_init(&trusted_roots);
    size_t length = (size_t)(ph_cacert_pem_end - ph_cacert_pem_start);
    int result = mbedtls_x509_crt_parse(&trusted_roots, ph_cacert_pem_start, length);
    if (result != 0) {
        mbedtls_x509_crt_free(&trusted_roots);
        return PH_NET_CERT;
    }
    roots_ready = 1;
    return 0;
}

int ph_net_tls_connect(const char *host, unsigned port, uint32_t timeout) {
    if (!host || !*host || !port || port > 65535 || !timeout)
        return PH_NET_INVALID;
    int result = initialize_crypto();
    if (result)
        return result;
    result = initialize_roots();
    if (result)
        return result;
    TlsConnection *connection = NULL;
    for (unsigned i = 0; i < TLS_CONNECTIONS; i++)
        if (!connections[i].active) {
            connection = &connections[i];
            break;
        }
    if (!connection)
        return PH_NET_NOMEM;

    memset(connection, 0, sizeof(*connection));
    connection->socket = -1;
    connection->started = timer_get_ticks();
    connection->timeout = timeout;
    connection->handle = TLS_HANDLE_BASE + (int)(next_handle++ & 0x3fffffffu);
    if (next_handle > 0x3fffffffu)
        next_handle = 1;
    connection->active = 1;
    mbedtls_ssl_init(&connection->ssl);
    mbedtls_ssl_config_init(&connection->config);

    connection->socket = ph_net_tcp_connect(host, port, remaining(connection));
    if (connection->socket < 0) {
        result = connection->socket;
        goto failed;
    }
    if (mbedtls_ssl_config_defaults(&connection->config, MBEDTLS_SSL_IS_CLIENT,
                                    MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
        result = PH_NET_TLS;
        goto failed;
    }
    mbedtls_ssl_conf_authmode(&connection->config, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&connection->config, &trusted_roots, NULL);
    mbedtls_ssl_conf_min_tls_version(&connection->config, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&connection->config, MBEDTLS_SSL_VERSION_TLS1_3);
    if (mbedtls_ssl_setup(&connection->ssl, &connection->config) != 0 ||
        mbedtls_ssl_set_hostname(&connection->ssl, host) != 0) {
        result = PH_NET_TLS;
        goto failed;
    }
    mbedtls_ssl_set_bio(&connection->ssl, connection, tls_send, NULL, tls_recv_timeout);
    for (;;) {
        if (!remaining(connection)) {
            result = PH_NET_TIMEOUT;
            goto failed;
        }
        int handshake = mbedtls_ssl_handshake(&connection->ssl);
        if (!handshake)
            break;
        if (handshake == MBEDTLS_ERR_SSL_WANT_READ || handshake == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        trace_tls_error(handshake);
        result = mbedtls_ssl_get_verify_result(&connection->ssl) ? PH_NET_CERT : PH_NET_TLS;
        if (handshake == MBEDTLS_ERR_SSL_TIMEOUT)
            result = PH_NET_TIMEOUT;
        goto failed;
    }
    if (mbedtls_ssl_get_verify_result(&connection->ssl) != 0) {
        result = PH_NET_CERT;
        goto failed;
    }
    return connection->handle;

failed:
    ph_net_tls_close(connection->handle);
    return result;
}

int ph_net_tls_send(int handle, const void *data, size_t length, uint32_t timeout) {
    TlsConnection *connection = lookup(handle);
    if (!connection || (!data && length) || length > INT32_MAX || !timeout)
        return PH_NET_INVALID;
    connection->started = timer_get_ticks();
    connection->timeout = timeout;
    size_t written = 0;
    while (written < length) {
        int result = mbedtls_ssl_write(&connection->ssl, (const unsigned char *)data + written,
                                       length - written);
        if (result > 0) {
            written += (size_t)result;
            continue;
        }
        if (result == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
            continue;
        if (result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE) {
            if (remaining(connection))
                continue;
            return written ? (int)written : PH_NET_TIMEOUT;
        }
        if (result == MBEDTLS_ERR_SSL_TIMEOUT)
            return written ? (int)written : PH_NET_TIMEOUT;
        trace_tls_error(result);
        return written ? (int)written : PH_NET_TLS;
    }
    return (int)written;
}

int ph_net_tls_recv(int handle, void *data, size_t capacity, uint32_t timeout) {
    TlsConnection *connection = lookup(handle);
    if (!connection || (!data && capacity) || capacity > INT32_MAX || !timeout)
        return PH_NET_INVALID;
    if (!capacity)
        return 0;
    connection->started = timer_get_ticks();
    connection->timeout = timeout;
    for (;;) {
        int result = mbedtls_ssl_read(&connection->ssl, data, capacity);
        if (result >= 0)
            return result;
        if (result == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
            continue;
        if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
            return 0;
        if (result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE) {
            if (remaining(connection))
                continue;
            return PH_NET_TIMEOUT;
        }
        if (result == MBEDTLS_ERR_SSL_TIMEOUT)
            return PH_NET_TIMEOUT;
        if (result == MBEDTLS_ERR_SSL_CONN_EOF)
            return PH_NET_CLOSED;
        trace_tls_error(result);
        return PH_NET_TLS;
    }
}

int ph_net_tls_close(int handle) {
    TlsConnection *connection = lookup(handle);
    if (!connection)
        return PH_NET_INVALID;
    if (connection->socket >= 0)
        ph_net_close(connection->socket);
    mbedtls_ssl_free(&connection->ssl);
    mbedtls_ssl_config_free(&connection->config);
    memset(connection, 0, sizeof(*connection));
    return 0;
}
