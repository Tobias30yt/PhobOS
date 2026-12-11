#include "Python.h"
#include "boot_trace.h"
#include "console.h"
#include "python_runtime.h"
#include "shell.h"

static int initialized;
static int initialization_failed;
static int running;
static int initialize(void) {
    if (initialized)
        return 0;
    if (initialization_failed) {
        console_writeln("Python initialization previously failed; reboot required.");
        return -1;
    }
    boot_trace("[PYTHON] initializing CPython 3.13.11\r\n");
    /* The framebuffer console currently displays plain text, not ANSI SGR. */
    if (setenv("TERM", "dumb", 1)) {
        console_writeln("Cannot initialize Python environment.");
        return -1;
    }
    PyConfig config;
    PyConfig_InitIsolatedConfig(&config);
    config.site_import = 0;
    config.install_signal_handlers = 0;
    config.parse_argv = 0;
    config.write_bytecode = 0;
    config.module_search_paths_set = 1;
    config.buffered_stdio = 0;
    PyStatus status = PyConfig_SetString(&config, &config.program_name, L"/python");
    if (!PyStatus_Exception(status))
        status = PyConfig_SetString(&config, &config.home, L"/");
    if (!PyStatus_Exception(status))
        status = PyWideStringList_Append(&config.module_search_paths, L"/PYTHON.ZIP");
    if (!PyStatus_Exception(status))
        status = PyWideStringList_Append(&config.module_search_paths, L"/");
    if (!PyStatus_Exception(status))
        status = Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    if (PyStatus_Exception(status)) {
        initialization_failed = 1;
        console_write("Python initialization failed: ");
        console_writeln(status.err_msg ? status.err_msg : "unknown error");
        boot_trace("[PYTHON] initialization FAILED\r\n");
        return -1;
    }
    Py_SetRecursionLimit(512);
    initialized = 1;
    boot_trace("[PYTHON] initialized\r\n");
    return 0;
}
static int run_source(const char *source, const char *filename) {
    if (!source || !filename || running) {
        console_writeln("Python is already running or received invalid input.");
        return -1;
    }
    if (initialize())
        return -1;
    running = 1;
    PyErr_Clear();
    PyObject *main = PyImport_AddModule("__main__");
    if (!main)
        goto setup_error;
    PyObject *dict = PyModule_GetDict(main);
    PyObject *name = PyUnicode_FromString(filename);
    if (!name)
        goto setup_error;
    PyObject *argv = PyList_New(1);
    if (!argv) {
        Py_DECREF(name);
        goto setup_error;
    }
    Py_INCREF(name);
    PyList_SET_ITEM(argv, 0, name);
    int setup = PySys_SetObject("argv", argv);
    Py_DECREF(argv);
    if (!setup)
        setup = PyDict_SetItemString(dict, "__file__", name);
    Py_DECREF(name);
    if (setup)
        goto setup_error;
    PyObject *code = Py_CompileString(source, filename, Py_file_input);
    PyObject *result = code ? PyEval_EvalCode(code, dict, dict) : NULL;
    Py_XDECREF(code);
    int failed = result == NULL;
    if (failed) {
        if (PyErr_ExceptionMatches(PyExc_SystemExit)) {
            PyErr_Clear();
            console_writeln("Python script exited.");
        } else
            PyErr_PrintEx(0);
    } else
        Py_DECREF(result);
    PyObject *out = PySys_GetObject("stdout");
    if (out && out != Py_None) {
        PyObject *flush = PyObject_CallMethod(out, "flush", NULL);
        Py_XDECREF(flush);
        if (PyErr_Occurred())
            PyErr_Clear();
    }
    running = 0;
    return failed ? -1 : 0;
setup_error:
    if (PyErr_Occurred())
        PyErr_PrintEx(0);
    PyErr_Clear();
    running = 0;
    return -1;
}
int ph_python_run(const char *source) { return run_source(source, "<string>"); }
void command_python(char *args) {
    if (!args || !*args) {
        console_writeln("CPython 3.13.11: python -c CODE | python FILE.PY");
        console_writeln("Example: python -c print(sum(i*i for i in range(10)))");
        return;
    }
    if (!strncmp(args, "-c ", 3)) {
        char *code = args + 3;
        size_t n = strlen(code);
        if (n >= 2 && ((code[0] == '\"' && code[n - 1] == '\"') ||
                       (code[0] == '\'' && code[n - 1] == '\''))) {
            code[n - 1] = 0;
            code++;
        }
        ph_python_run(code);
        return;
    }
    FILE *f = fopen(args, "rb");
    if (!f) {
        console_writeln("Cannot open Python script.");
        return;
    }
    if (fseek(f, 0, SEEK_END)) {
        fclose(f);
        return;
    }
    long length = ftell(f);
    rewind(f);
    if (length < 0 || length > 1024 * 1024) {
        fclose(f);
        console_writeln("Python script exceeds 1 MiB.");
        return;
    }
    char *source = malloc((size_t)length + 1);
    if (!source) {
        fclose(f);
        console_writeln("Out of memory.");
        return;
    }
    size_t read = fread(source, 1, (size_t)length, f);
    fclose(f);
    if (read != (size_t)length) {
        free(source);
        console_writeln("Cannot read Python script.");
        return;
    }
    source[length] = 0;
    run_source(source, args);
    free(source);
}
int ph_python_smoke(void) {
    const char *test = "import sys, json, os, time, phobos\n"
                       "assert sys.version_info[:3] == (3, 13, 11)\n"
                       "assert sum(i*i for i in range(100)) == 328350\n"
                       "assert 2**100 == 1267650600228229401496703205376\n"
                       "assert 2.5**3 == 15.625 and (-7.5 % 2.0) == 0.5\n"
                       "assert ('Gr\\u00fc\\u00dfe \\U0001f680').encode('utf-8').decode('utf-8') "
                       "== 'Gr\\u00fc\\u00dfe \\U0001f680'\n"
                       "assert json.loads(json.dumps({'a': [1, 2, 3]}))['a'] == [1, 2, 3]\n"
                       "assert 'PYTHON.ZIP' in os.listdir('/')\n"
                       "assert open('/PYTHON.ZIP', 'rb').read(2) == b'PK'\n"
                       "assert time.monotonic() >= 0\n"
                       "try:\n    1/0\nexcept ZeroDivisionError:\n    pass\nelse:\n    raise "
                       "AssertionError('exception handling')\n"
                       "import sys\n"
                       "assert sys.getrecursionlimit() == 512\n"
                       "def recurse(n=0): return recurse(n+1)\n"
                       "try: recurse()\nexcept RecursionError: pass\nelse: raise "
                       "AssertionError('recursion guard')\n"
                       "try: bytearray(128*1024*1024)\nexcept MemoryError: pass\nelse: raise "
                       "AssertionError('memory limit')\n"
                       "print('PHOBOS_PYTHON_TEST_PASS', sys.version.split()[0], 6*7)\n";
    int result = ph_python_run(test);
    char command[] = "python -c \"shell_answer=6*7;print('PHOBOS_SHELL_TEST_PASS',shell_answer)\"";
    shell_execute(command);
    char file[] = "python HELLO.PY";
    shell_execute(file);
    if (ph_python_run("assert shell_answer == 42 and demo_answer == 42\n"))
        result = -1;
    if (ph_python_run("raise ValueError('expected smoke exception')\n") != -1)
        result = -1;
    if (ph_python_run("raise SystemExit(0)\n") != -1)
        result = -1;
    if (ph_python_run("print('PHOBOS_RECOVERY_TEST_PASS')\n"))
        result = -1;
    boot_trace(result ? "[PYTHON] SMOKE FAIL\r\n" : "[PYTHON] SMOKE PASS\r\n");
    return result;
}
/* Smoke tests: because "it compiled" is not a personality. */
