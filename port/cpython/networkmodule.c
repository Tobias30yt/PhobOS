#include "Python.h"
#include "memory.h"
#include "network.h"

#define CAPSULE "phobos.network.socket"
static PyObject *error(int result) {
    PyObject *type = result == PH_NET_TIMEOUT   ? PyExc_TimeoutError
                     : result == PH_NET_INVALID ? PyExc_ValueError
                                                : PyExc_OSError;
    PyErr_SetString(type, ph_net_error(result));
    return NULL;
}
static int timeout_ok(int ms) {
    if (ms < 0 || ms > 120000) {
        PyErr_SetString(PyExc_ValueError, "timeout must be 0..120000 milliseconds");
        return 0;
    }
    return 1;
}
static void release_socket(PyObject *object) {
    int *handle = PyCapsule_GetPointer(object, CAPSULE);
    if (handle) {
        if (*handle >= 0)
            ph_net_close(*handle);
        PyMem_Free(handle);
    } else
        PyErr_Clear();
}
static PyObject *new_socket(int handle) {
    if (handle < 0)
        return error(handle);
    int *owned = PyMem_Malloc(sizeof(*owned));
    if (!owned) {
        ph_net_close(handle);
        return PyErr_NoMemory();
    }
    *owned = handle;
    PyObject *capsule = PyCapsule_New(owned, CAPSULE, release_socket);
    if (!capsule) {
        ph_net_close(handle);
        PyMem_Free(owned);
    }
    return capsule;
}
static int *socket_handle(PyObject *object) { return PyCapsule_GetPointer(object, CAPSULE); }
static PyObject *info(PyObject *self, PyObject *args) {
    (void)self;
    (void)args;
    PhNetInfo n;
    ph_net_info(&n);
    return Py_BuildValue("{s:i,s:i,s:i,s:s,s:s,s:s,s:s,s:(sss),s:I,s:I,s:I}", "present", n.present,
                         "link", n.link, "configured", n.configured, "ipv4", n.ipv4, "mask", n.mask,
                         "gateway", n.gateway, "dns", n.dns, "ipv6", n.ipv6[0], n.ipv6[1],
                         n.ipv6[2], "rx", n.rx, "tx", n.tx, "dropped", n.dropped);
}
static PyObject *wait_network(PyObject *self, PyObject *args) {
    (void)self;
    int timeout = 10000;
    if (!PyArg_ParseTuple(args, "|i", &timeout) || !timeout_ok(timeout))
        return NULL;
    int r = ph_net_wait((uint32_t)timeout);
    if (r)
        return error(r);
    Py_RETURN_NONE;
}
static PyObject *poll_network(PyObject *self, PyObject *args) {
    (void)self;
    (void)args;
    ph_net_poll();
    Py_RETURN_NONE;
}
static PyObject *lookup_host(PyObject *self, PyObject *args) {
    (void)self;
    const char *host;
    int ipv6 = 0, timeout = 10000;
    char address[48];
    if (!PyArg_ParseTuple(args, "s|pi", &host, &ipv6, &timeout) || !timeout_ok(timeout))
        return NULL;
    int r = ph_net_resolve(host, address, ipv6, (uint32_t)timeout);
    return r ? error(r) : PyUnicode_FromString(address);
}
static PyObject *tcp_connect(PyObject *self, PyObject *args) {
    (void)self;
    const char *host;
    int port, timeout = 10000, ipv6 = 0;
    if (!PyArg_ParseTuple(args, "si|ip", &host, &port, &timeout, &ipv6) || !timeout_ok(timeout))
        return NULL;
    return new_socket(ph_net_tcp_connect_family(host, (unsigned)port, ipv6, (uint32_t)timeout));
}
static PyObject *tcp_listen(PyObject *self, PyObject *args) {
    (void)self;
    int port, ipv6 = 0;
    if (!PyArg_ParseTuple(args, "i|p", &port, &ipv6))
        return NULL;
    return new_socket(ph_net_tcp_listen((unsigned)port, ipv6));
}
static PyObject *tcp_accept(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    int timeout = 10000;
    if (!PyArg_ParseTuple(args, "O|i", &sock, &timeout) || !timeout_ok(timeout))
        return NULL;
    int *h = socket_handle(sock);
    if (!h)
        return NULL;
    return new_socket(ph_net_tcp_accept(*h, (uint32_t)timeout));
}
static PyObject *tcp_send(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    Py_buffer data;
    int timeout = 10000;
    if (!PyArg_ParseTuple(args, "Oy*|i", &sock, &data, &timeout))
        return NULL;
    if (!timeout_ok(timeout)) {
        PyBuffer_Release(&data);
        return NULL;
    }
    int *h = socket_handle(sock);
    if (!h) {
        PyBuffer_Release(&data);
        return NULL;
    }
    int r = ph_net_tcp_send(*h, data.buf, (size_t)data.len, (uint32_t)timeout);
    PyBuffer_Release(&data);
    return r < 0 ? error(r) : PyLong_FromLong(r);
}
static PyObject *tcp_recv(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    int size = 4096, timeout = 10000;
    if (!PyArg_ParseTuple(args, "O|ii", &sock, &size, &timeout) || !timeout_ok(timeout))
        return NULL;
    if (size < 0 || size > 4 * 1024 * 1024)
        return error(PH_NET_INVALID);
    int *h = socket_handle(sock);
    if (!h)
        return NULL;
    PyObject *bytes = PyBytes_FromStringAndSize(NULL, size);
    if (!bytes)
        return NULL;
    int r = ph_net_tcp_recv(*h, PyBytes_AS_STRING(bytes), (size_t)size, (uint32_t)timeout);
    if (r < 0) {
        Py_DECREF(bytes);
        return error(r);
    }
    if (_PyBytes_Resize(&bytes, r))
        return NULL;
    return bytes;
}
static PyObject *udp_open(PyObject *self, PyObject *args) {
    (void)self;
    int port = 0, ipv6 = 0;
    if (!PyArg_ParseTuple(args, "|ip", &port, &ipv6))
        return NULL;
    return new_socket(ph_net_udp_open((unsigned)port, ipv6));
}
static PyObject *udp_sendto(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    const char *host;
    int port, timeout = 10000;
    Py_buffer data;
    if (!PyArg_ParseTuple(args, "Osiy*|i", &sock, &host, &port, &data, &timeout))
        return NULL;
    if (!timeout_ok(timeout)) {
        PyBuffer_Release(&data);
        return NULL;
    }
    int *h = socket_handle(sock);
    if (!h) {
        PyBuffer_Release(&data);
        return NULL;
    }
    int r =
        ph_net_udp_send(*h, host, (unsigned)port, data.buf, (size_t)data.len, (uint32_t)timeout);
    PyBuffer_Release(&data);
    return r < 0 ? error(r) : PyLong_FromLong(r);
}
static PyObject *udp_recvfrom(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    int size = 65535, timeout = 10000;
    char address[48];
    unsigned port;
    if (!PyArg_ParseTuple(args, "O|ii", &sock, &size, &timeout) || !timeout_ok(timeout))
        return NULL;
    if (size < 0 || size > 65535)
        return error(PH_NET_INVALID);
    int *h = socket_handle(sock);
    if (!h)
        return NULL;
    PyObject *bytes = PyBytes_FromStringAndSize(NULL, size);
    if (!bytes)
        return NULL;
    int r = ph_net_udp_recv(*h, PyBytes_AS_STRING(bytes), (size_t)size, address, &port,
                            (uint32_t)timeout);
    if (r < 0) {
        Py_DECREF(bytes);
        return error(r);
    }
    if (_PyBytes_Resize(&bytes, r))
        return NULL;
    return Py_BuildValue("N(sI)", bytes, address, port);
}
static PyObject *close_socket(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *sock;
    if (!PyArg_ParseTuple(args, "O", &sock))
        return NULL;
    int *h = socket_handle(sock);
    if (!h)
        return NULL;
    if (*h >= 0) {
        ph_net_close(*h);
        *h = -1;
    }
    Py_RETURN_NONE;
}
static PyObject *http_get(PyObject *self, PyObject *args) {
    (void)self;
    const char *url;
    int limit = 1024 * 1024, timeout = 15000;
    if (!PyArg_ParseTuple(args, "s|ii", &url, &limit, &timeout) || !timeout_ok(timeout))
        return NULL;
    if (limit <= 0 || limit > 4 * 1024 * 1024)
        return error(PH_NET_INVALID);
    uint8_t *body;
    size_t length;
    unsigned status;
    int r = ph_net_http_get(url, &body, &length, &status, (size_t)limit, (uint32_t)timeout);
    if (r)
        return error(r);
    PyObject *bytes = PyBytes_FromStringAndSize((const char *)body, (Py_ssize_t)length);
    kfree(body);
    if (!bytes)
        return NULL;
    return Py_BuildValue("IN", status, bytes);
}
static PyMethodDef methods[] = {
    {"netinfo", info, METH_NOARGS, "Return adapter addresses, link state and counters."},
    {"net_wait", wait_network, METH_VARARGS, "Wait for DHCP (timeout_ms=10000)."},
    {"net_poll", poll_network, METH_NOARGS, "Service network from CPU-bound Python loops."},
    {"resolve", lookup_host, METH_VARARGS,
     "resolve(host, ipv6=False, timeout_ms=10000) -> address"},
    {"tcp_connect", tcp_connect, METH_VARARGS,
     "tcp_connect(host, port, timeout_ms=10000, ipv6=False) -> socket"},
    {"tcp_listen", tcp_listen, METH_VARARGS, "tcp_listen(port, ipv6=False) -> listener"},
    {"tcp_accept", tcp_accept, METH_VARARGS, "tcp_accept(listener, timeout_ms=10000) -> socket"},
    {"tcp_send", tcp_send, METH_VARARGS,
     "tcp_send(socket, bytes, timeout_ms=10000) -> bytes queued (may be partial)"},
    {"tcp_recv", tcp_recv, METH_VARARGS,
     "tcp_recv(socket, size=4096, timeout_ms=10000) -> bytes; empty at EOF"},
    {"udp_open", udp_open, METH_VARARGS, "udp_open(port=0, ipv6=False) -> socket"},
    {"udp_sendto", udp_sendto, METH_VARARGS,
     "udp_sendto(socket, host, port, bytes, timeout_ms=10000)"},
    {"udp_recvfrom", udp_recvfrom, METH_VARARGS,
     "udp_recvfrom(socket, size=65535, timeout_ms=10000) -> (bytes, (address, port))"},
    {"socket_close", close_socket, METH_VARARGS,
     "Close a socket; also closed automatically on garbage collection."},
    {"http_get", http_get, METH_VARARGS,
     "http_get(url, limit=1048576, timeout_ms=15000) -> (status, body bytes); HTTP and verified HTTPS."},
    {NULL, NULL, 0, NULL}};
int ph_python_network_add(PyObject *module) { return PyModule_AddFunctions(module, methods); }
