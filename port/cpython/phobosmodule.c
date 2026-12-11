#include "Python.h"
#include "audio.h"
static PyObject *tone(PyObject *self, PyObject *args) {
    (void)self;
    unsigned hz = 440, ms = 250;
    if (!PyArg_ParseTuple(args, "|II", &hz, &ms))
        return NULL;
    if (hz < 20 || hz > 12000 || !ms || ms > 1000) {
        PyErr_SetString(PyExc_ValueError, "frequency 20..12000 Hz, duration 1..1000 ms required");
        return NULL;
    }
    if (audio_tone(hz, ms)) {
        PyErr_SetString(PyExc_OSError, "AC97 unavailable or playback failed");
        return NULL;
    }
    Py_RETURN_NONE;
}
static PyObject *play_pcm(PyObject *self, PyObject *args) {
    (void)self;
    Py_buffer input;
    if (!PyArg_ParseTuple(args, "y*", &input))
        return NULL;
    if (input.len % 4) {
        PyBuffer_Release(&input);
        PyErr_SetString(PyExc_ValueError, "PCM must contain complete stereo s16le frames");
        return NULL;
    }
    const int16_t *samples = input.buf;
    size_t frames = (size_t)input.len / 4;
    int error = 0;
    while (frames) {
        size_t n = frames > 48000 ? 48000 : frames;
        if (audio_play(samples, n)) {
            error = 1;
            break;
        }
        samples += n * 2;
        frames -= n;
    }
    PyBuffer_Release(&input);
    if (error) {
        PyErr_SetString(PyExc_OSError, "AC97 unavailable or playback failed");
        return NULL;
    }
    Py_RETURN_NONE;
}
static PyMethodDef methods[] = {
    {"tone", tone, METH_VARARGS, "Play an AC97 test tone (frequency=440, milliseconds=250)."},
    {"play_pcm", play_pcm, METH_VARARGS,
     "Play 48000 Hz stereo signed 16-bit little-endian PCM bytes."},
    {NULL, NULL, 0, NULL}};
static struct PyModuleDef module = {PyModuleDef_HEAD_INIT, "phobos", "PhobOS native hardware APIs",
                                    -1, methods};
int ph_python_network_add(PyObject *module);
PyMODINIT_FUNC PyInit_phobos(void) {
    PyObject *m = PyModule_Create(&module);
    if (m && ph_python_network_add(m)) {
        Py_DECREF(m);
        return NULL;
    }
    return m;
}
/* This reset path is boring on purpose. The alternative is packet archaeology. */
