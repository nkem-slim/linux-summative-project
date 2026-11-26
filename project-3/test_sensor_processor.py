import sensor_processor

data = [10.5, 25.0, 110.0, 35.5, 18.2, 42.0, 99.9]

print("data:", data)
print("filter_readings(20, 40):", sensor_processor.filter_readings(data, 20.0, 40.0))
print("count_outliers(20, 40):", sensor_processor.count_outliers(data, 20.0, 40.0))
print("moving_average([10,20,30,40], 2):", sensor_processor.moving_average([10.0, 20.0, 30.0, 40.0], 2))
print("maximum_difference([10,25,40,15]):", sensor_processor.maximum_difference([10.0, 25.0, 40.0, 15.0]))
print("sensor_summary([10,25,40,15]):", sensor_processor.sensor_summary([10.0, 25.0, 40.0, 15.0]))

print()
print("-- invalid input tests --")

# empty dataset
try:
    sensor_processor.maximum_difference([])
except ValueError as e:
    print("empty data correctly rejected:", e)

# wrong type for data (not a list/tuple)
try:
    sensor_processor.filter_readings("not a list", 0.0, 100.0)
except TypeError as e:
    print("non list/tuple input correctly rejected:", e)

# invalid moving-average window size
try:
    sensor_processor.moving_average([1.0, 2.0, 3.0], 5)
except ValueError as e:
    print("invalid window size correctly rejected:", e)

# non-numeric item inside the list
try:
    sensor_processor.filter_readings([1.0, "bad", 3.0], 0.0, 10.0)
except TypeError as e:
    print("non-numeric item correctly rejected:", e)

# minimum greater than maximum
try:
    sensor_processor.count_outliers(data, 40.0, 20.0)
except ValueError as e:
    print("minimum > maximum correctly rejected:", e)
