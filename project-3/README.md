# Project 3 - Developing a Python C Extension for IoT Sensor Data Filtering and Analysis

**Environment:** Python 3.14 (CPython), built with `setuptools` against the Python C API (`Python.h`). No external libraries - only the standard CPython headers and `stdlib.h` for `malloc`/`free`.

## 1. C extension source file

[sensor_processor.c](sensor_processor.c)

## 2. Build configuration

[setup.py](setup.py)

```bash
cd project-3
python3 setup.py build_ext --inplace
```

This produces `sensor_processor.cpython-314-x86_64-linux-gnu.so` in the current directory, importable directly as `import sensor_processor`.

## 3. Python test program

[test_sensor_processor.py](test_sensor_processor.py)

```bash
python3 test_sensor_processor.py
```

Exercises all five functions on sample data, then runs five invalid-input cases (empty data, wrong type, invalid window size, non-numeric item, minimum greater than maximum) to confirm each one raises the correct exception.

## 4. Execution evidence

![execution evidence 1](screenshots/project-3-execution-0.png)

![execution evidence 2](screenshots/project-3-execution-1.png)

The screenshot shows, in order:
1. `python3 setup.py build_ext --inplace` building the extension with no warnings.
2. `python3 test_sensor_processor.py` producing correct results for all five functions and correctly rejecting all five invalid inputs.
3. `python3 -c "import sensor_processor; help(sensor_processor)"` showing the module and per-function docstrings, confirming the extension is documented and introspectable like any other Python module.

## How the implementation satisfies each requirement

**Python C API integration** - every function is a `static PyObject*` taking `(PyObject* self, PyObject* args)`, registered in `SensorProcessorMethods[]` and exposed through `PyModuleDef`/`PyInit_sensor_processor`. Arguments are parsed with `PyArg_ParseTuple` using format codes (`"Odd"`, `"On"`, `"O"`) matching each function's signature.

**C-only numerical processing** - `get_double_array()` converts the incoming Python list/tuple into a plain `double*` array once per call (via `PySequence_GetItem` + `PyFloat_AsDouble`), so every statistic (filtering, counting, summing, min/max, sliding-window averages) is computed with plain C arithmetic on `double`s, not through further Python API calls in the hot loops.

**Input validation and exceptions** - `get_double_array` rejects non list/tuple input (`PyExc_TypeError`) and any non-numeric element (`PyFloat_AsDouble` sets a `TypeError`, detected with `PyErr_Occurred`). `filter_readings`/`count_outliers` reject `minimum > maximum`, `moving_average` rejects a window outside `[1, count]`, and `maximum_difference`/`sensor_summary` reject empty data - all via `PyErr_SetString` with a `ValueError`, matching the exceptions a native Python function would raise.

**Reference and memory management** - every new `PyObject*` created inside a loop (`PyFloat_FromDouble` results appended to a list) is `Py_DECREF`'d immediately after `PyList_Append` takes its own reference, so no references are leaked. The temporary `double*` buffer from `get_double_array` is `free()`'d on every return path, including each error path, before the function returns.

**Performance** - `filter_readings`, `count_outliers`, `maximum_difference` and `sensor_summary` are a single O(n) pass (sensor_summary uses two passes: one for min/max/sum, one for the above-average count). `moving_average` uses a running sum - adding the incoming value and subtracting the one leaving the window - giving O(n) instead of the naive O(n * window) approach of re-summing every window from scratch.

**Code documentation** - every function carries a comment above it stating what it computes and its time complexity, and every non-obvious C API call (reference ownership, error checks) has a comment on its own line directly above it, matching the commenting style used throughout the other projects.
