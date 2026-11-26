#include <Python.h>
#include <stdlib.h>

// converts a Python list/tuple of numbers into a plain C array of doubles.
// on success returns 1 and fills *values/*count (caller must free(*values)).
// on failure returns 0 and leaves a Python exception set.
static int get_double_array(PyObject* data, double** values, Py_ssize_t* count)
{
    if (!PyList_Check(data) && !PyTuple_Check(data))
    {
        PyErr_SetString(PyExc_TypeError, "data must be a list or tuple of numbers");
        return 0;
    }

    Py_ssize_t n = PySequence_Size(data);
    double* arr = NULL;

    if (n > 0)
    {
        arr = malloc(n * sizeof(double));
        if (arr == NULL)
        {
            PyErr_NoMemory();
            return 0;
        }
    }

    int i;
    for (i = 0; i < n; i++)
    {
        // get the next item from the list/tuple (new reference)
        PyObject* item = PySequence_GetItem(data, i);
        // converts int/float to double
        double value = PyFloat_AsDouble(item);
        // we are done with our reference
        Py_DECREF(item);

        // PyFloat_AsDouble already set a TypeError if conversion failed
        if (PyErr_Occurred())
        {
            free(arr);
            return 0;
        }

        arr[i] = value;
    }

    *values = arr;
    *count = n;
    return 1;
}

// 1. filter_readings(data, minimum, maximum)
// returns a new list containing only the readings within [minimum, maximum].
// time complexity: O(n), one pass over the data.
static PyObject* filter_readings(PyObject* self, PyObject* args)
{
    PyObject* data;
    double minimum, maximum;

    if (!PyArg_ParseTuple(args, "Odd", &data, &minimum, &maximum))
    {
        return NULL;
    }

    if (minimum > maximum)
    {
        PyErr_SetString(PyExc_ValueError, "minimum must not be greater than maximum");
        return NULL;
    }

    double* values;
    Py_ssize_t count;
    if (!get_double_array(data, &values, &count))
    {
        return NULL;
    }

    PyObject* result = PyList_New(0);
    int i;
    for (i = 0; i < count; i++)
    {
        if (values[i] >= minimum && values[i] <= maximum)
        {
            // new reference
            PyObject* num = PyFloat_FromDouble(values[i]);
            // list takes its own reference when appended
            PyList_Append(result, num);
            // drop our reference now that the list holds its own
            Py_DECREF(num);
        }
    }

    free(values);
    return result;
}

// 2. count_outliers(data, minimum, maximum)
// returns how many readings fall outside [minimum, maximum].
// time complexity: O(n), one pass over the data.
static PyObject* count_outliers(PyObject* self, PyObject* args)
{
    PyObject* data;
    double minimum, maximum;

    if (!PyArg_ParseTuple(args, "Odd", &data, &minimum, &maximum))
    {
        return NULL;
    }

    if (minimum > maximum)
    {
        PyErr_SetString(PyExc_ValueError, "minimum must not be greater than maximum");
        return NULL;
    }

    double* values;
    Py_ssize_t count;
    if (!get_double_array(data, &values, &count))
    {
        return NULL;
    }

    Py_ssize_t outliers = 0;
    int i;
    for (i = 0; i < count; i++)
    {
        if (values[i] < minimum || values[i] > maximum)
        {
            outliers++;
        }
    }

    free(values);
    return PyLong_FromSsize_t(outliers);
}

// 3. moving_average(data, window)
// returns a list of (len(data) - window + 1) averages, one per sliding window.
// uses a running sum (add the new value, subtract the one leaving the window)
// instead of re-summing every window from scratch.
// time complexity: O(n) instead of the naive O(n * window).
static PyObject* moving_average(PyObject* self, PyObject* args)
{
    PyObject* data;
    Py_ssize_t window;

    if (!PyArg_ParseTuple(args, "On", &data, &window))
    {
        return NULL;
    }

    double* values;
    Py_ssize_t count;
    if (!get_double_array(data, &values, &count))
    {
        return NULL;
    }

    if (window < 1 || window > count)
    {
        free(values);
        PyErr_SetString(PyExc_ValueError, "window must be between 1 and the number of readings");
        return NULL;
    }

    PyObject* result = PyList_New(0);

    double sum = 0.0;
    int i;
    for (i = 0; i < window; i++)
    {
        sum += values[i];
    }

    PyObject* first_avg = PyFloat_FromDouble(sum / window);
    PyList_Append(result, first_avg);
    Py_DECREF(first_avg);

    for (i = window; i < count; i++)
    {
        // slide the window forward by one: add the new value, drop the oldest
        sum += values[i] - values[i - window];
        PyObject* avg = PyFloat_FromDouble(sum / window);
        PyList_Append(result, avg);
        Py_DECREF(avg);
    }

    free(values);
    return result;
}

// 4. maximum_difference(data)
// returns max(data) - min(data).
// time complexity: O(n), one pass over the data.
static PyObject* maximum_difference(PyObject* self, PyObject* args)
{
    PyObject* data;

    if (!PyArg_ParseTuple(args, "O", &data))
    {
        return NULL;
    }

    double* values;
    Py_ssize_t count;
    if (!get_double_array(data, &values, &count))
    {
        return NULL;
    }

    if (count == 0)
    {
        free(values);
        PyErr_SetString(PyExc_ValueError, "data must not be empty");
        return NULL;
    }

    double minimum = values[0];
    double maximum = values[0];
    int i;
    for (i = 1; i < count; i++)
    {
        if (values[i] < minimum) minimum = values[i];
        if (values[i] > maximum) maximum = values[i];
    }

    free(values);
    return PyFloat_FromDouble(maximum - minimum);
}

// 5. sensor_summary(data)
// returns a dict: samples, minimum, maximum, average, above_average.
// average = sum(data) / samples.
// time complexity: O(n), two passes over the data (one for min/max/mean,
// one to count readings above the mean).
static PyObject* sensor_summary(PyObject* self, PyObject* args)
{
    PyObject* data;

    if (!PyArg_ParseTuple(args, "O", &data))
    {
        return NULL;
    }

    double* values;
    Py_ssize_t count;
    if (!get_double_array(data, &values, &count))
    {
        return NULL;
    }

    if (count == 0)
    {
        free(values);
        PyErr_SetString(PyExc_ValueError, "data must not be empty");
        return NULL;
    }

    double minimum = values[0];
    double maximum = values[0];
    double sum = 0.0;
    int i;
    for (i = 0; i < count; i++)
    {
        if (values[i] < minimum) minimum = values[i];
        if (values[i] > maximum) maximum = values[i];
        sum += values[i];
    }
    double average = sum / count;

    Py_ssize_t above_average = 0;
    for (i = 0; i < count; i++)
    {
        if (values[i] > average)
        {
            above_average++;
        }
    }

    free(values);

    // Py_BuildValue creates a new dict and all its new reference items in one go
    return Py_BuildValue("{s:n,s:d,s:d,s:d,s:n}", "samples", count, "minimum", minimum, "maximum", maximum, "average", average, "above_average", above_average);
}

// method table: maps the Python-visible function names to the C functions above
static PyMethodDef SensorProcessorMethods[] = {
    {"filter_readings", filter_readings, METH_VARARGS, "Filter readings within an inclusive range."},
    {"count_outliers", count_outliers, METH_VARARGS, "Count readings outside an inclusive range."},
    {"moving_average", moving_average, METH_VARARGS, "Compute the moving average for a given window size."},
    {"maximum_difference", maximum_difference, METH_VARARGS, "Compute the difference between the max and min readings."},
    {"sensor_summary", sensor_summary, METH_VARARGS, "Compute summary statistics for the readings."},
    {NULL, NULL, 0, NULL}
};

// module definition
static struct PyModuleDef sensor_processor_module = {
    PyModuleDef_HEAD_INIT,
    "sensor_processor",
    "C extension for IoT sensor data filtering and analysis.",
    -1,
    SensorProcessorMethods
};

// module initialisation function, called by Python on import
PyMODINIT_FUNC PyInit_sensor_processor(void)
{
    return PyModule_Create(&sensor_processor_module);
}
