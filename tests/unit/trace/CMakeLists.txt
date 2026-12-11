add_unit_test(trace-recorder recorder_test.cpp)
target_sources(trace-recorder-test PRIVATE
    memory_capture_test.cpp
    external_step_test.cpp
    external_call_test.cpp
    path_sharing_test.cpp)
add_unit_test(trace-window window_test.cpp)
