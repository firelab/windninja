set(ENV{WINDNINJA_DATA} "${DATA}")
set(ENV{CPL_DEBUG} "NINJA")

function(check_solver name expected)
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/solver-selection/${name}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(
        COMMAND "${CLI}" "${DATA}/cli_domainAverage.cfg"
                --elevation_file "${DATA}/missoula_valley.tif" --output_path "${dir}"
        WORKING_DIRECTORY "${dir}"
        RESULT_VARIABLE result OUTPUT_VARIABLE log ERROR_VARIABLE log)
    if(NOT result STREQUAL "0" OR NOT log MATCHES "${expected}" OR
       log MATCHES "Retrying with the legacy solver")
        message(FATAL_ERROR "Unexpected solver selection for ${name} (exit ${result})\n${log}")
    endif()
endfunction()

unset(ENV{WN_LAB_ROW})
if(STENCIL)
    check_solver(default "Structured mass solver converged")
else()
    check_solver(default "Using legacy mass solver")
endif()
set(ENV{WN_LAB_ROW} "0")
check_solver(legacy "Using legacy mass solver")
