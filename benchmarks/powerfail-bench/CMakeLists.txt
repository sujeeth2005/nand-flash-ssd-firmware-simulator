# PowerFail-Bench: runs storage code written against a raw-flash C API on nandsim's FlashModel
# (no FTL) and cuts power at every flash program/erase.
add_executable(powerfail_bench src/harness.cpp src/kv_naive.cpp src/kv_log.cpp)
target_include_directories(powerfail_bench PRIVATE include)
target_link_libraries(powerfail_bench PRIVATE nandsim)
nandsim_configure(powerfail_bench)
