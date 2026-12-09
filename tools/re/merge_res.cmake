# Concatenates two .res streams (launcher + replacer) into one merged stream.
# Invoked from Silkroad/Launcher/app/CMakeLists.txt as:
#   cmake -DIN1=<a.res> -DIN2=<b.res> -DOUT=<merged.res> -P merge_res.cmake
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E cat "${IN1}" "${IN2}"
    OUTPUT_FILE "${OUT}"
    RESULT_VARIABLE _merge_result
)
if(NOT _merge_result EQUAL 0)
    message(FATAL_ERROR "failed to merge ${IN1} + ${IN2} -> ${OUT}")
endif()
